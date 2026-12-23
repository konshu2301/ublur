import Clutter from 'gi://Clutter';
import GLib from 'gi://GLib';
import St from 'gi://St';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

// Tuning constants for macOS-like Dock magnification
const MAX_SCALE = 1.55;      // peak icon magnification factor
const WAVE_RADIUS = 2.25;    // raised-cosine wave half-width (in icon pitch units)
const GAP_SCALE = 0.35;      // how much inter-icon gaps breathe with adjacent zoom
const ENTER_SPEED = 24;      // exponential smoothing rate when magnifying (1/s)
const EXIT_SPEED = 14;       // exponential smoothing rate when relaxing (1/s)
const TRACK_SPEED = 28;      // pointer smoothing rate along the dock (1/s)
const EDGE_PAD_X = 28;       // horizontal hysteresis padding around dock pill (px)
const TOP_PAD_ACTIVE = 22;   // extra vertical hysteresis above magnified icons (px)
const MIN_DT = 0.001;
const MAX_DT = 0.05;

export default class DockMagnify extends Extension {
    enable() {
        this._amount = 0;
        this._on = false;
        this._px = 0;
        this._smoothPx = 0;
        this._hasSmoothPx = false;
        this._lastTime = 0;

        this._cont = null;
        this._top = null;
        this._slider = null;
        this._bg = null;
        this._base = null;
        this._savedClips = [];
        this._copies = new Map();
        this._items = [];

        this._layer = new St.Widget({
            name: 'dockmagnify-layer',
            reactive: false,
        });
        Main.layoutManager.uiGroup.add_child(this._layer);

        // Compositor-synced frame loop (runs only while active or animating)
        this._timeline = new Clutter.Timeline({
            duration: 1000,
            repeat_count: -1,
            actor: this._layer,
        });
        this._timelineId = this._timeline.connect('new-frame', () => {
            try {
                this._step();
            } catch (e) {
                console.error(`dockmagnify: ${e}\n${e.stack}`);
                this._reset();
                this._stopLoop();
            }
        });

        // Instant pointer tracking without idle polling
        this._motionId = global.stage.connect('captured-event', (_actor, event) => {
            const type = event.type();
            if (type !== Clutter.EventType.MOTION && type !== Clutter.EventType.LEAVE)
                return Clutter.EVENT_PROPAGATE;
            if (type === Clutter.EventType.LEAVE) {
                this._on = false;
                if (this._amount > 0)
                    this._startLoop();
                return Clutter.EVENT_PROPAGATE;
            }
            const [px, py] = event.get_coords();
            this._handlePointer(px, py);
            return Clutter.EVENT_PROPAGATE;
        });

        this._overviewId = Main.overview.connect('showing', () => {
            this._on = false;
            this._reset();
            this._stopLoop();
        });
        this._overviewHiddenId = Main.overview.connect('hiding', () => {
            this._on = false;
            this._reset();
            this._stopLoop();
        });
    }

    disable() {
        if (this._motionId) {
            global.stage.disconnect(this._motionId);
            this._motionId = 0;
        }
        if (this._overviewId) {
            Main.overview.disconnect(this._overviewId);
            this._overviewId = 0;
        }
        if (this._overviewHiddenId) {
            Main.overview.disconnect(this._overviewHiddenId);
            this._overviewHiddenId = 0;
        }
        this._stopLoop();
        if (this._timelineId && this._timeline) {
            this._timeline.disconnect(this._timelineId);
            this._timelineId = 0;
        }
        this._timeline = null;
        this._reset();
        if (this._layer) {
            this._layer.destroy();
            this._layer = null;
        }
        this._cont = this._top = this._slider = this._bg = this._base = this._copies = null;
    }

    _startLoop() {
        if (!this._timeline.is_playing()) {
            this._lastTime = GLib.get_monotonic_time();
            this._timeline.start();
        }
    }

    _stopLoop() {
        if (this._timeline?.is_playing())
            this._timeline.stop();
        this._lastTime = 0;
    }

    _find(actor, test) {
        if (!actor)
            return null;
        if (test(actor))
            return actor;
        for (const c of actor.get_children()) {
            const r = this._find(c, test);
            if (r)
                return r;
        }
        return null;
    }

    _collect(actor, out) {
        for (const c of actor.get_children()) {
            if (!c.visible)
                continue;
            if (c.has_style_class_name?.('dash-item-container'))
                out.push({it: c, icon: this._find(c, a => a instanceof St.Icon)});
            else if (c.has_style_class_name?.('dash-separator'))
                out.push({it: c, icon: null});
            else
                this._collect(c, out);
        }
    }

    _ensureDock() {
        if (this._cont?.get_stage() && this._bg?.get_stage() && this._top?.get_stage())
            return true;

        this._reset();
        const ui = Main.layoutManager.uiGroup;
        const cont = this._find(ui, a => a.name === 'dashtodockContainer');
        if (!cont)
            return false;

        let top = cont;
        while (top.get_parent() && top.get_parent() !== ui)
            top = top.get_parent();
        if (top.get_parent() !== ui)
            return false;

        const bg = this._find(cont, a => a.has_style_class_name?.('dash-background'));
        if (!bg)
            return false;

        // DashSlideContainer hard-clips its child horizontally & vertically in
        // vfunc_allocate, which cuts off the rounded ends of .dash-background
        // when magnified. Track it so we can check slideX and unclip safely.
        let slider = null;
        let a = bg.get_parent();
        while (a && a !== ui) {
            if (typeof a.slideX === 'number' && typeof a.child !== 'undefined') {
                slider = a;
                break;
            }
            a = a.get_parent();
        }

        this._cont = cont;
        this._top = top;
        this._slider = slider;
        this._bg = bg;
        this._positionLayer();
        return true;
    }

    _positionLayer() {
        // Place icon overlay directly ABOVE the dock container so tooltips,
        // right-click menus, and popups remain on top of magnified icons.
        const ui = Main.layoutManager.uiGroup;
        if (this._layer && this._top && this._top.get_parent() === ui)
            ui.set_child_above_sibling(this._layer, this._top);
    }

    _captureBaseline() {
        const found = [];
        this._collect(this._cont, found);
        if (!found.length)
            return null;

        const [bx, by] = this._bg.get_transformed_position();
        const [bw, bh] = this._bg.get_transformed_size();
        if (!Number.isFinite(bx + by + bw + bh) || bw <= 0 || bh <= 0)
            return null;

        const items = found.map(o => {
            const [x, y] = o.it.get_transformed_position();
            const [w, h] = o.it.get_transformed_size();
            let iconSize = 0;
            let iconLift = 0;
            if (o.icon) {
                const [, iy] = o.icon.get_transformed_position();
                const [iw, ih] = o.icon.get_transformed_size();
                iconSize = Math.min(iw, ih);
                iconLift = (y + h) - (iy + ih);
            }
            return {
                it: o.it,
                icon: o.icon,
                left: x,
                width: w,
                height: h,
                bottom: y + h,
                centerX: x + w / 2,
                iconSize,
                iconLift,
            };
        }).sort((a, b) => a.left - b.left);

        // Compute horizontal pitch unit from real icon containers only
        const iconItems = items.filter(o => o.icon && o.width > 0);
        if (!iconItems.length)
            return null;
        const unit = Math.max(...iconItems.map(o => o.width));

        const firstLeft = items[0].left;
        const lastRight = items[items.length - 1].left + items[items.length - 1].width;
        const gaps = items.map((o, i) => (i === 0 ? 0 : o.left - (items[i - 1].left + items[i - 1].width)));

        return {
            items,
            gaps,
            unit,
            firstLeft,
            lastRight,
            baseSpan: lastRight - firstLeft,
            bgLeft: bx,
            bgTop: by,
            bgWidth: bw,
            bgHeight: bh,
            bgCenterX: bx + bw / 2,
        };
    }

    _unclipDock() {
        // Remove DashSlideContainer's clip so magnified .dash-background
        // rounded ends and edge items aren't sliced off vertically.
        const sliderChild = this._slider?.child;
        if (sliderChild?.has_clip)
            sliderChild.remove_clip();

        if (!this._savedClips.length && this._bg) {
            let a = this._bg.get_parent();
            while (a && a !== Main.layoutManager.uiGroup) {
                if (a.clip_to_allocation) {
                    this._savedClips.push(a);
                    a.clip_to_allocation = false;
                }
                a = a.get_parent();
            }
        }
    }

    _restoreClips() {
        for (const a of this._savedClips) {
            try {
                a.clip_to_allocation = true;
            } catch (_e) { /* destroyed */ }
        }
        this._savedClips = [];
        try {
            this._slider?.queue_relayout();
        } catch (_e) { /* destroyed */ }
    }

    _isDockSettled(mon) {
        if (this._slider && this._slider.slideX < 0.05)
            return false;
        const [bx, by] = this._bg.get_transformed_position();
        const [bw, bh] = this._bg.get_transformed_size();
        if (!Number.isFinite(bx + by + bw + bh) || bh < 20 || bw < 40)
            return false;
        const monBottom = mon.y + mon.height;
        // Allow magnification immediately as the dock begins sliding up;
        // dy = liveBgTop - base.bgTop keeps overlay icons locked to it.
        return by < monBottom - 4;
    }

    _inZone(px, py) {
        if (!this._cont?.visible)
            return false;

        const mon = Main.layoutManager.currentMonitor;
        if (!mon)
            return false;

        // Always read resting bounds from baseline while magnifying,
        // otherwise read live container bounds while un-magnified.
        let left, right, baseTop, baseH;
        if (this._base) {
            left = this._base.bgLeft - this._extraHalf() - EDGE_PAD_X;
            right = this._base.bgLeft + this._base.bgWidth + this._extraHalf() + EDGE_PAD_X;
            baseH = this._base.bgHeight;
            baseTop = this._base.bgTop;
        } else {
            const [bx, by] = this._bg.get_transformed_position();
            const [bw, bh] = this._bg.get_transformed_size();
            if (!Number.isFinite(bx + by + bw + bh) || bh < 20 || bw < 40)
                return false;
            left = bx - EDGE_PAD_X;
            right = bx + bw + EDGE_PAD_X;
            baseTop = by;
            baseH = bh;
        }

        const monBottom = mon.y + mon.height;
        const triggerTop = this._on
            ? baseTop - baseH * (MAX_SCALE - 1) - TOP_PAD_ACTIVE
            : baseTop - 8;

        return px >= left && px <= right && py >= triggerTop && py <= monBottom;
    }

    _extraHalf() {
        return this._lastExtra ? this._lastExtra / 2 : 0;
    }

    _handlePointer(px, py) {
        if (!this._ensureDock())
            return;

        this._px = px;
        const near = this._inZone(px, py);
        if (near !== this._on)
            this._on = near;

        if (near || this._amount > 0)
            this._startLoop();
    }

    _ensureCopy(item, sf) {
        let entry = this._copies.get(item.icon);
        const targetSide = Math.round(item.iconSize * MAX_SCALE);
        const targetIconSize = Math.max(1, Math.ceil(targetSide / sf));

        if (!entry) {
            const actor = new St.Icon({reactive: false});
            actor.set_pivot_point(0.5, 1);
            this._layer.add_child(actor);
            entry = {
                actor,
                gicon: null,
                iconName: null,
                styleClass: null,
                iconSize: 0,
                side: 0,
            };
            this._copies.set(item.icon, entry);
        }

        // Only mutate icon source/size when it actually changes — avoids
        // per-frame texture re-rasterization and flicker.
        const gicon = item.icon.gicon ?? null;
        const iconName = gicon ? null : (item.icon.icon_name ?? null);
        const styleClass = item.icon.style_class ?? '';

        if (entry.gicon !== gicon) {
            entry.actor.gicon = gicon;
            entry.gicon = gicon;
        }
        if (iconName && entry.iconName !== iconName) {
            entry.actor.icon_name = iconName;
            entry.iconName = iconName;
        }
        if (entry.styleClass !== styleClass) {
            entry.actor.style_class = styleClass;
            entry.styleClass = styleClass;
        }
        if (entry.iconSize !== targetIconSize) {
            entry.actor.icon_size = targetIconSize;
            entry.iconSize = targetIconSize;
        }
        if (entry.side !== targetSide) {
            entry.actor.set_size(targetSide, targetSide);
            entry.side = targetSide;
        }

        return entry;
    }

    _step() {
        if (!this._ensureDock()) {
            this._reset();
            this._stopLoop();
            return;
        }

        const now = GLib.get_monotonic_time();
        const rawDt = this._lastTime ? (now - this._lastTime) / 1e6 : (1 / 60);
        this._lastTime = now;
        const dt = Math.min(MAX_DT, Math.max(MIN_DT, rawDt));

        // Re-check pointer against zone in case dock hid or overview opened
        const mon = Main.layoutManager.currentMonitor;
        const [px, py] = global.get_pointer();
        this._px = px;
        const inZone = this._inZone(px, py);
        const settled = mon ? this._isDockSettled(mon) : false;

        // If dock hasn't finished sliding up from autohide yet, wait cleanly
        // until slideX reaches 1 and the pill is fully above the screen bottom.
        if (!this._base && !settled) {
            if (!inZone) {
                this._on = false;
                this._stopLoop();
            }
            return;
        }

        // If the dock starts sliding completely off-screen while magnified, release cleanly.
        if (this._base && !settled) {
            this._on = false;
            this._reset();
            this._stopLoop();
            return;
        }

        this._on = inZone;

        // Frame-rate-independent exponential smoothing for wave amplitude
        const target = this._on ? 1 : 0;
        const rate = this._on ? ENTER_SPEED : EXIT_SPEED;
        this._amount += (target - this._amount) * (1 - Math.exp(-rate * dt));

        if (!this._on && this._amount < 0.004) {
            this._reset();
            this._stopLoop();
            return;
        }

        // Capture immutable baseline ONCE when magnification starts
        if (!this._base) {
            this._base = this._captureBaseline();
            if (!this._base) {
                this._reset();
                this._stopLoop();
                return;
            }
            this._items = this._base.items;
            this._smoothPx = px;
            this._hasSmoothPx = true;
            this._positionLayer();
        } else {
            // Detect dock item additions/removals/reordering while active
            const current = [];
            this._collect(this._cont, current);
            if (current.length !== this._items.length ||
                current.some((f, i) => f.it !== this._items[i]?.it)) {
                const amount = this._amount;
                this._reset();
                this._amount = amount;
                this._base = this._captureBaseline();
                if (!this._base) {
                    this._stopLoop();
                    return;
                }
                this._items = this._base.items;
            }
        }

        // Clamp pointer horizontally inside dock bounds to avoid edge pulling
        const clampMin = this._base.firstLeft;
        const clampMax = this._base.lastRight;
        const targetPx = Math.min(clampMax, Math.max(clampMin, this._px));
        if (!this._hasSmoothPx) {
            this._smoothPx = targetPx;
            this._hasSmoothPx = true;
        } else {
            this._smoothPx += (targetPx - this._smoothPx) * (1 - Math.exp(-TRACK_SPEED * dt));
        }

        this._renderFrame();
    }

    _renderFrame() {
        const base = this._base;
        const sf = St.ThemeContext.get_for_stage(global.stage).scale_factor;
        const n = base.items.length;

        // 1. Compute raised-cosine magnification scale for each item
        const scales = new Array(n);
        for (let i = 0; i < n; i++) {
            const o = base.items[i];
            if (!o.icon) {
                scales[i] = 1;
                continue;
            }
            const d = Math.abs(this._smoothPx - o.centerX) / (WAVE_RADIUS * base.unit);
            const wave = d < 1 ? (Math.cos(d * Math.PI) + 1) / 2 : 0;
            scales[i] = 1 + (MAX_SCALE - 1) * wave * this._amount;
        }

        // 2. Layout magnified positions left-to-right with breathing gaps
        const newLefts = new Array(n);
        newLefts[0] = base.firstLeft;
        for (let i = 1; i < n; i++) {
            const prev = base.items[i - 1];
            const avgScale = (scales[i - 1] + scales[i]) / 2;
            const gap = base.gaps[i] * (1 + GAP_SCALE * (avgScale - 1));
            newLefts[i] = newLefts[i - 1] + prev.width * scales[i - 1] + gap;
        }
        const totalNewSpan = (newLefts[n - 1] + base.items[n - 1].width * scales[n - 1]) - base.firstLeft;
        const extra = totalNewSpan - base.baseSpan;
        this._lastExtra = extra;

        // Symmetric expansion keeps the dock centered and prevents padding jumps
        const originShift = -extra / 2;

        // 3. Unclip DashSlideContainer & expand the dock glass pill smoothly
        //    (frost@tonikroos auto-follows .dash-background on before-paint)
        this._unclipDock();
        if (this._bg) {
            this._bg.set_pivot_point(0.5, 0.5);
            this._bg.scale_x = (base.bgWidth + extra) / base.bgWidth;
            this._bg.translation_x = 0;
        }

        // Keep overlay icons locked to the live vertical position of the dock
        const [, liveBgTop] = this._bg.get_transformed_position();
        const dy = Number.isFinite(liveBgTop) ? (liveBgTop - base.bgTop) : 0;

        // Pick at most ONE tooltip to show this frame (closest hovered item to pointer)
        let bestLabelIdx = -1;
        let bestLabelDist = Infinity;
        for (let i = 0; i < n; i++) {
            const o = base.items[i];
            const label = o.it.label ?? o.it._label ?? o.it.child?.label;
            if (!label?.visible || !label.get_stage())
                continue;
            const isHovered = Boolean(o.it.hover || o.it.child?.hover);
            if (!isHovered)
                continue;
            const cx = newLefts[i] + originShift + (o.width * scales[i]) / 2;
            const dist = Math.abs(this._px - cx);
            if (dist < bestLabelDist) {
                bestLabelDist = dist;
                bestLabelIdx = i;
            }
        }

        // 4. Translate real item containers horizontally so hover/click hitboxes
        //    and running dots stay aligned on the baseline WITHOUT scaling dots
        for (let i = 0; i < n; i++) {
            const o = base.items[i];
            const s = scales[i];
            const newCenterX = newLefts[i] + originShift + (o.width * s) / 2;
            try {
                o.it.scale_x = 1;
                o.it.scale_y = 1;
                o.it.translation_x = newCenterX - o.centerX;
            } catch (_e) { /* destroyed */ }

            if (!o.icon || o.iconSize <= 0)
                continue;

            const entry = this._ensureCopy(o, sf);
            const scaledRatio = s / MAX_SCALE;
            const iconBottom = o.bottom + dy - o.iconLift * s;
            const iconTop = iconBottom - o.iconSize * s;
            entry.actor.set_position(
                newCenterX - entry.side / 2,
                iconBottom - entry.side
            );
            entry.actor.scale_x = scaledRatio;
            entry.actor.scale_y = scaledRatio;
            try {
                o.icon.opacity = 0;
            } catch (_e) { /* destroyed */ }

            // Lift ONLY the single winning hovered icon's tooltip above the magnified icon
            try {
                const label = o.it.label ?? o.it._label ?? o.it.child?.label;
                if (label?.visible && label.get_stage()) {
                    if (i === bestLabelIdx) {
                        const ui = Main.layoutManager.uiGroup;
                        if (label.get_parent() === ui && this._layer?.get_parent() === ui)
                            ui.set_child_above_sibling(label, this._layer);
                        const [lw, lh] = label.get_transformed_size();
                        const lx = Math.round(newCenterX - lw / 2);
                        const ly = Math.round(iconTop - lh - 10);
                        label.set_position(lx, ly);
                        if (label.opacity < 255) {
                            label.remove_all_transitions();
                            label.opacity = 255;
                        }
                    } else {
                        label.remove_all_transitions();
                        label.hide();
                    }
                }
            } catch (_e) { /* label gone */ }
        }
    }

    _reset() {
        for (const o of this._items) {
            try {
                o.it.scale_x = 1;
                o.it.scale_y = 1;
                o.it.translation_x = 0;
                if (o.icon)
                    o.icon.opacity = 255;
            } catch (_e) { /* destroyed */ }
        }
        try {
            if (this._bg) {
                this._bg.scale_x = 1;
                this._bg.translation_x = 0;
            }
        } catch (_e) { /* destroyed */ }
        this._restoreClips();
        this._items = [];
        this._base = null;
        this._lastExtra = 0;
        this._hasSmoothPx = false;
        this._copies?.clear();
        this._layer?.destroy_all_children();
        this._amount = 0;
    }
}
