import Cairo from 'cairo';
import Clutter from 'gi://Clutter';
import GIRepository from 'gi://GIRepository?version=3.0';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Meta from 'gi://Meta';
import Shell from 'gi://Shell';
import St from 'gi://St';
import UPower from 'gi://UPowerGlib';
import * as Mpris from 'resource:///org/gnome/shell/ui/mpris.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import * as ShellSlider from 'resource:///org/gnome/shell/ui/slider.js';
import * as AppDisplay from 'resource:///org/gnome/shell/ui/appDisplay.js';
import * as ModalDialog from 'resource:///org/gnome/shell/ui/modalDialog.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';
import * as SwitcherPopup from 'resource:///org/gnome/shell/ui/switcherPopup.js';
import * as MessageTray from 'resource:///org/gnome/shell/ui/messageTray.js';
import {Extension, InjectionManager} from 'resource:///org/gnome/shell/extensions/extension.js';

// Prefer the extension's bundled FrostBlur library (uBlur squircle mask + opacity-aware fade).
let Blur = null;
let hasSmoothing = false;
try {
    const extDir = Gio.File.new_for_uri(import.meta.url).get_parent().get_path();
    const blurLib = GLib.build_filenamev([extDir, 'blur', 'lib']);
    const blurGir = GLib.build_filenamev([blurLib, 'girepository-1.0']);
    const repo = GIRepository.Repository.dup_default();
    repo.prepend_search_path(blurGir);
    repo.prepend_library_path(blurLib);
    Blur = (await import('gi://FrostBlur?version=1.0')).default;
    hasSmoothing = true;
} catch (e) {
    console.error(`frost: FrostBlur load failed, falling back to Blur: ${e}`);
    try {
        Blur = (await import('gi://Blur?version=1.0')).default;
    } catch (_e) {
        console.log('frost: rounded blur not installed, blur corners stay square');
    }
}

const APPS = /^(org\.gnome\.|net\.nokyan\.Resources|com\.tonikroos\.devswitch|thunar)/i;
const RADIUS = 6;
const BRIGHTNESS = 1.00;
const CORNER_RADIUS = 32;
const CORNER_SMOOTHING = 0.60;

const DOCK_RADIUS = 6;
const DOCK_BRIGHTNESS = 1.00;
const DOCK_CORNER_RADIUS = 27;
const DOCK_SMOOTH = 1.00;

const QS_RADIUS = 7;
const QS_BRIGHTNESS = 1.00;
const QS_SLIDER_RADIUS = 35;   // 0.37 * 72 (row height)
const QS_SLIDER_SMOOTH = 0.60;
const QS_SLIDER_BLUR = 4;
const QS_SLIDER_BRIGHT = 1.00;
const QS_MEDIA_RADIUS = 35;    // 0.22 * 160 (2u + gap)
const QS_MEDIA_SMOOTH = 0.60;
const QS_MEDIA_BLUR = 4;
const QS_MEDIA_BRIGHT = 1.00;
const QS_TOGGLE_RADIUS = 35;
const QS_TOGGLE_SMOOTH = 0.60;
const QS_TOGGLE_BLUR = 4;
const QS_TOGGLE_BRIGHT = 1.00;
const QS_SYS_RADIUS = 35;
const QS_SYS_SMOOTH = 0.60;
const QS_SYS_BLUR = 4;
const QS_SYS_BRIGHT = 1.00;
const QS_CARD_RADIUS = 20;
const QS_CARD_SMOOTH = 0.60;
const QS_CARD_BLUR = 4;
const QS_CARD_BRIGHT = 1.00;
const MENU_RADIUS = 10;
const MENU_BRIGHTNESS = 1.00;
const MENU_CORNER_RADIUS = 27;
const MENU_SMOOTH = 1.00;
const MODAL_RADIUS = 24;
const MODAL_SMOOTH = 0.60;
const FOLDER_RADIUS = 35;
const FOLDER_SMOOTH = 0.60;
const SWITCHER_RADIUS = 35;
const SWITCHER_SMOOTH = 0.60;
const NOTIF_RADIUS = 27;
const NOTIF_SMOOTH = 1.00;
const OSD_RADIUS = 40;
const OSD_SMOOTH = 0.95;
const CAL_CORNER_RADIUS = 27;
const CAL_SMOOTH = 1.00;

const GLASS_PRESET = {
    qs_media: 0,
    qs_slider: 1,
    qs_toggle: 2,
    qs_sys: 3,
    qs_card: 4,
    dock: 5,
    window: 6,
    menu: 7,
    modal: 8,
    folder: 9,
    switcher: 10,
    notif: 11,
    osd: 12,
    cal_events: 13,
};

const TYPES = [Meta.WindowType.NORMAL, Meta.WindowType.DIALOG, Meta.WindowType.MODAL_DIALOG];

function makeBlur(radius, brightness, cornerRadius, cornerSmoothing = CORNER_SMOOTHING, liquidGlass = 1.0, glassPreset = 0) {
    if (Blur) {
        try {
            const params = {
                mode: Blur.BlurMode.BACKGROUND,
                radius,
                brightness,
                corner_radius: cornerRadius,
            };
            if (hasSmoothing) {
                params.corner_smoothing = cornerSmoothing;
                params.liquid_glass = liquidGlass;
                params.glass_preset = glassPreset;
            }
            return new Blur.BlurEffect(params);
        } catch (e) {
            console.error(`frost: rounded blur failed, using plain blur: ${e}`);
        }
    }
    return new Shell.BlurEffect({radius, brightness, mode: Shell.BlurMode.BACKGROUND});
}

function setCorner(effect, r, smoothing = CORNER_SMOOTHING) {
    try {
        if (!Blur || !(effect instanceof Blur.BlurEffect))
            return;
        effect.corner_radius = r;
        if (hasSmoothing)
            effect.corner_smoothing = r > 0 ? smoothing : 0;
    } catch (_e) {
        // plain blur: nothing to round
    }
}

function cornerFor(win) {
    try {
        if (win.is_fullscreen() || (win.maximized_horizontally && win.maximized_vertically))
            return 0;
    } catch (_e) {
        // keep default
    }
    return CORNER_RADIUS;
}

export default class FrostExtension extends Extension {
    enable() {
        const ublur = GLib.build_filenamev([GLib.get_home_dir(), '.themes', 'ublur', 'gnome-shell', 'gnome-shell.css']);
        if (GLib.file_test(ublur, GLib.FileTest.EXISTS)) {
            Main.setThemeStylesheet(ublur);
            Main.loadTheme();
        }
        this._panelCss = this.dir.get_child('panel.css');
        this._setupOverviewBg();
        this._folderBlurs = new Map();
        const blurFolder = dialog => {
            const card = dialog?._viewBox;
            if (!card || this._folderBlurs.has(card))
                return;
            const effect = makeBlur(10, 1.0, FOLDER_RADIUS, FOLDER_SMOOTH, 1.0, GLASS_PRESET.folder);
            card.add_effect(effect);
            this._folderBlurs.set(card, effect);
            card.connect('destroy', () => this._folderBlurs?.delete(card));
        };
        const ext = this;
        const blurCard = (card, radius = MENU_RADIUS, brightness = MENU_BRIGHTNESS, corner = MENU_CORNER_RADIUS, smoothing = MENU_SMOOTH, preset = GLASS_PRESET.menu) => {
            if (!card || this._folderBlurs.has(card) || this._actorBlurs?.has(card))
                return;
            const effect = makeBlur(radius, brightness, corner, smoothing, 1.0, preset);
            if (!effect)
                return;
            card.add_effect(effect);
            this._folderBlurs.set(card, effect);
            card.connect('destroy', () => this._folderBlurs?.delete(card));
        };
        this._injections = new InjectionManager();
        const findModalCard = root => {
            if (!root)
                return null;
            if (root.has_style_class_name?.('modal-dialog'))
                return root;
            for (const c of root.get_children?.() ?? []) {
                const hit = findModalCard(c);
                if (hit)
                    return hit;
            }
            return null;
        };
        this._injections.overrideMethod(ModalDialog.ModalDialog.prototype, 'open',
            original => function (...args) {
                const res = original.apply(this, args);
                const card = findModalCard(this.dialogLayout) ?? findModalCard(this) ?? this._dialog;
                if (card)
                    blurCard(card, MENU_RADIUS, MENU_BRIGHTNESS, MODAL_RADIUS, MODAL_SMOOTH, GLASS_PRESET.modal);
                return res;
            });
        // Every remaining popup/context menu except Quick Settings outer container
        this._injections.overrideMethod(PopupMenu.PopupMenu.prototype, 'open',
            original => function (...args) {
                if (this !== Main.panel.statusArea.quickSettings?.menu) {
                    ext._setBoxPointerRedirect(this._boxPointer);
                    const isDate = this === Main.panel.statusArea.dateMenu?.menu;
                    blurCard(this.box, MENU_RADIUS, MENU_BRIGHTNESS,
                        isDate ? CAL_CORNER_RADIUS : MENU_CORNER_RADIUS,
                        isDate ? CAL_SMOOTH : MENU_SMOOTH,
                        isDate ? GLASS_PRESET.cal_events : GLASS_PRESET.menu);
                    if (isDate) {
                        const blurMessages = actor => {
                            if (!actor) return;
                            if (actor.has_style_class_name?.('message'))
                                blurCard(actor, MENU_RADIUS, MENU_BRIGHTNESS, NOTIF_RADIUS, NOTIF_SMOOTH, GLASS_PRESET.notif);
                            actor.get_children?.().forEach(blurMessages);
                        };
                        blurMessages(this.box);
                    }
                }
                return original.apply(this, args);
            });
        // Alt+Tab / App Switcher / Workspace Switcher cards
        this._injections.overrideMethod(SwitcherPopup.SwitcherPopup.prototype, 'show',
            original => function (...args) {
                const ok = original.apply(this, args);
                if (ok)
                    blurCard(this._switcherList, MENU_RADIUS, MENU_BRIGHTNESS, SWITCHER_RADIUS, SWITCHER_SMOOTH, GLASS_PRESET.switcher);
                return ok;
            });
        // Notification banners
        this._injections.overrideMethod(MessageTray.MessageTray.prototype, '_showNotification',
            original => function (...args) {
                const res = original.apply(this, args);
                blurCard(this._banner, MENU_RADIUS, MENU_BRIGHTNESS, NOTIF_RADIUS, NOTIF_SMOOTH, GLASS_PRESET.notif);
                return res;
            });
        // OSD windows (volume, brightness, caps-lock, mic)
        Main.osdWindowManager?._osdWindows?.forEach(w => blurCard(w._hbox, MENU_RADIUS, MENU_BRIGHTNESS, OSD_RADIUS, OSD_SMOOTH, GLASS_PRESET.osd));
        // pill thumb on Shell sliders, like the GTK ones
        this._injections.overrideMethod(ShellSlider.Slider.prototype, 'vfunc_repaint',
            original => function () {
                original.call(this);
                const cr = this.get_context();
                const [width, height] = this.get_surface_size();
                const k = this._handleRadius / 8;
                if (!this._frostDrag) {
                    this._frostDrag = {on: false};
                    const set = on => { this._frostDrag.on = on; this.queue_repaint(); };
                    this.connect('drag-begin', () => set(true));
                    this.connect('drag-end', () => set(false));
                }
                const glass = this._frostDrag.on;
                const w = (glass ? 40 : 30) * k, h = Math.min((glass ? 26 : 20) * k, height), r = h / 2;
                let x = this._handleRadius +
                    (width - 2 * this._handleRadius) * this._value / this._maxValue;
                if (this.get_text_direction() === Clutter.TextDirection.RTL)
                    x = width - x;
                x = Math.max(w / 2, Math.min(width - w / 2, x));
                const y = height / 2;
                const capsule = () => {
                    cr.newSubPath();
                    cr.arc(x - w / 2 + r, y, r, Math.PI / 2, 3 * Math.PI / 2);
                    cr.arc(x + w / 2 - r, y, r, -Math.PI / 2, Math.PI / 2);
                    cr.closePath();
                };
                if (glass) {
                    // same geometry as GTK's slider-glass.svg (80x52 units)
                    cr.save();
                    cr.translate(x - w / 2, y - h / 2);
                    cr.scale(w / 80, h / 52);
                    cr.moveTo(5, 10.6);
                    cr.curveTo(1.85, 14.9, 0, 20.2, 0, 26);
                    cr.curveTo(0, 31.8, 1.85, 37.1, 5, 41.4);
                    cr.curveTo(5, 36, 9, 32, 14, 32);
                    cr.lineTo(19, 32);
                    cr.arcNegative(19, 26, 6, Math.PI / 2, -Math.PI / 2);
                    cr.lineTo(14, 20);
                    cr.curveTo(9, 20, 5, 16, 5, 10.6);
                    cr.closePath();
                    cr.setSourceRGBA(0.21, 0.52, 0.89, 1);
                    cr.fill();
                    cr.restore();
                    capsule();
                    cr.setSourceRGBA(1, 1, 1, 0.55);
                    cr.setLineWidth(1 * k);
                    cr.stroke();
                } else {
                    capsule();
                    cr.setSourceRGBA(1, 1, 1, 1);
                    cr.fill();
                }
                cr.$dispose();
            });
        this._injections.overrideMethod(AppDisplay.AppDisplay.prototype, 'addFolderDialog',
            original => function (dialog) {
                original.call(this, dialog);
                blurFolder(dialog);
            });
        const apps = Main.overview._overview?._controls?._appDisplay;
        apps?._folderIcons?.forEach(icon => blurFolder(icon._dialog));
        St.ThemeContext.get_for_stage(global.stage).get_theme().load_stylesheet(this._panelCss);

        this._windows = new Map();
        this._actorBlurs = new Map();
        this._redirects = new Map();
        this._signals = [];
        this._qsAttached = false;
        this._menuHooked = new WeakSet();

        this._mapId = global.window_manager.connect('map', (_wm, actor) => this._add(actor));
        this._closeId = global.window_manager.connect('destroy', (_wm, actor) => { this._remove(actor); this._refresh(); });
        global.get_window_actors().forEach(actor => this._add(actor));

        const syncShell = () => {
            try {
                this._applyDock();
            } catch (e) {
                console.error(`frost dock: ${e}`);
            }
            try {
                this._applyQuickSettings();
            } catch (e) {
                console.error(`frost quick settings: ${e}`);
            }
            try {
                this._splitQs();
            } catch (e) {
                console.error(`frost qs split: ${e}`);
            }
            try {
                this._applyPanelMenus();
            } catch (e) {
                console.error(`frost menus: ${e}`);
            }
            try {
                this._uniformButtons();
            } catch (e) {
                console.error(`frost uniform: ${e}`);
            }
        };
        syncShell();
        this._shellTimer = GLib.timeout_add_seconds(GLib.PRIORITY_DEFAULT, 5, () => {
            syncShell();
            return GLib.SOURCE_CONTINUE;
        });
    }

    _connect(obj, signal, cb) {
        if (!obj)
            return;
        const id = obj.connect(signal, cb);
        this._signals.push([obj, id]);
    }

    _blurActor(actor, radius, brightness, cornerRadius, cornerSmoothing = CORNER_SMOOTHING, glassPreset = 0) {
        if (!actor || this._actorBlurs.has(actor))
            return null;
        const effect = makeBlur(radius, brightness, cornerRadius, cornerSmoothing, 1.0, glassPreset);
        if (!effect)
            return null;
        actor.add_effect(effect);
        const destroyId = actor.connect('destroy', () => {
            this._actorBlurs.delete(actor);
        });
        this._actorBlurs.set(actor, {effect, destroyId});
        return effect;
    }

    _setBoxPointerRedirect(bp) {
        if (!bp || this._redirects.has(bp))
            return;
        this._redirects.set(bp, bp.offscreen_redirect);
        bp.set_offscreen_redirect(Clutter.OffscreenRedirect.AUTOMATIC_FOR_OPACITY);
        this._connect(bp, 'destroy', () => this._redirects.delete(bp));
    }

    _macMedia(grid) {
        if (this._media)
            return;
        const holder = new St.Widget({layout_manager: new Clutter.FixedLayout(), width: 160, height: 72});
        const spacer = new Clutter.Actor({height: 72});
        const card = new St.BoxLayout({style_class: 'mac-media', width: 160, height: 160,
            orientation: Clutter.Orientation.VERTICAL});
        const art = new St.Icon({icon_size: 44, x_align: Clutter.ActorAlign.START});
        const title = new St.Label({style_class: 'mac-media-title'});
        const artist = new St.Label({style_class: 'mac-media-artist'});
        const row = new St.BoxLayout({x_align: Clutter.ActorAlign.CENTER});
        const source = new Mpris.MprisSource();
        const current = () => {
            const all = [...source.players];
            return all.find(p => p.status === 'Playing') ?? all[0];
        };
        const button = (icon, action) => {
            const b = new St.Button({style_class: 'mac-media-button', can_focus: true,
                child: new St.Icon({icon_name: icon, icon_size: 18})});
            b.connect('clicked', () => current()?.[action]());
            row.add_child(b);
            return b.child;
        };
        button('media-skip-backward-symbolic', 'previous');
        const play = button('media-playback-start-symbolic', 'playPause');
        button('media-skip-forward-symbolic', 'next');
        [art, title, artist, row].forEach(a => card.add_child(a));
        holder.add_child(card);

        const seen = new Set();
        const update = () => {
            if (!this._media)
                return;
            for (const p of source.players) {
                if (!seen.has(p)) {
                    seen.add(p);
                    this._connect(p, 'changed', update);
                }
            }
            const p = current();
            title.text = p?.trackTitle || 'Not Playing';
            artist.text = p?.trackArtists?.join(', ') ?? '';
            art.gicon = p?.trackCoverUrl
                ? new Gio.FileIcon({file: Gio.File.new_for_uri(p.trackCoverUrl)})
                : new Gio.ThemedIcon({name: 'audio-x-generic-symbolic'});
            play.icon_name = p?.status === 'Playing'
                ? 'media-playback-pause-symbolic' : 'media-playback-start-symbolic';
        };
        holder._macOwn = spacer._macOwn = true;
        this._media = {holder, spacer, source};
        this._connect(source, 'player-added', update);
        this._connect(source, 'player-removed', update);
        grid.add_child(holder);
        grid.add_child(spacer);
        this._blurActor(card, QS_MEDIA_BLUR, QS_MEDIA_BRIGHT, QS_MEDIA_RADIUS, QS_MEDIA_SMOOTH, GLASS_PRESET.qs_media);
        update();
    }

    _macLayout(menu) {
        const grid = menu._grid, lm = grid.layout_manager;
        const plan = [[/Wireless/, 2], ['holder', 2],
            [/^BluetoothToggle/, 1], [/Rfkill/, 1], ['spacer', 2],
            [/DoNotDisturb|Dnd/, 2], [/NightLight/, 1], [/DarkMode/, 1],
            [/NMBluetooth|NMModem|NMWired/, 2], [/PowerProfile/, 2],
            [/Brightness/, 4], [/OutputStream/, 4], [/InputStream/, 4], [/SystemItem/, 4]];
        lm.n_columns = 4;
        this._macGrid = grid;
        this._macSaved ??= new Map();
        this._macMedia(grid);
        let pos = 0;
        const kids = grid.get_children();
        for (const [re, span] of plan) {
            if (typeof re === 'string') {
                grid.set_child_at_index(this._media[re], pos++);
                lm.child_set_property(grid, this._media[re], 'column-span', span);
                continue;
            }
            for (const item of kids.filter(c => re.test(c.constructor.name))) {
                if (!this._macSaved.has(item))
                    this._connect(item, 'destroy', () => this._macSaved?.delete(item));
                const saved = this._macSaved.get(item) ?? {index: kids.indexOf(item), hidden: []};
                this._macSaved.set(item, saved);
                grid.set_child_at_index(item, pos++);
                lm.child_set_property(grid, item, 'column-span', span);
                if (span === 1 && !saved.box)
                    this._macCircle(item, saved);
            }
        }
    }

    _macCircle(item, saved) {
        const find = (a, cls) => a.has_style_class_name?.(cls) ? a
            : a.get_children().map(c => find(c, cls)).find(x => x);
        const icon = find(item, 'quick-toggle-icon');
        if (!icon)
            return;
        saved.box = icon.get_parent();
        saved.align = saved.box.x_align;
        const extra = saved.box.get_children().filter(c => c !== icon);
        extra.push(find(item, 'quick-toggle-menu-button'), find(item, 'quick-toggle-separator'));
        saved.hidden = extra.filter(a => a?.visible);
        saved.hidden.forEach(a => a.hide());
        saved.box.x_align = Clutter.ActorAlign.CENTER;
        item.add_style_class_name('mac-circle');
        if (/Bluetooth/.test(item.constructor.name)) item.add_style_class_name('mac-bt');
        item.style = 'min-width: 72px; max-width: 72px;';
        item.set_width(72);
        item.x_align = Clutter.ActorAlign.CENTER;
        item.x_expand = false;

        // tooltip (labels are hidden in circle mode)
        const label = find(item, 'quick-toggle-title');
        const text = label?.text || item.constructor.name;
        item.reactive = true;
        this._connect(item, 'notify::hover', () => {
            if (item.hover) {
                if (saved.tip)
                    return;
                saved.tip = new St.Label({style_class: 'dash-label frost-tip', text});
                Main.uiGroup.add_child(saved.tip);
                const [x, y] = item.get_transformed_position();
                const [w, h] = item.get_transformed_size();
                const [tw] = saved.tip.get_size();
                saved.tip.set_position(Math.round(x + (w - tw) / 2), Math.round(y + h + 6));
            } else if (saved.tip) {
                saved.tip.destroy();
                saved.tip = null;
                this._refresh();
            }
        });
    }

    // BACKGROUND blur keeps its last snapshot; repaint the stage so no stale squares stay behind
    _refresh() {
        try {
            global.stage.queue_redraw();
            if (this._refreshId)
                GLib.source_remove(this._refreshId);
            this._refreshId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, 120, () => {
                this._refreshId = 0;
                try { global.stage.queue_redraw(); } catch (_e) { /* shutting down */ }
                return GLib.SOURCE_REMOVE;
            });
        } catch (_e) {
            // stage not ready
        }
    }

    _macRestore() {
        const grid = this._macGrid;
        if (!grid)
            return;
        this._media?.holder.destroy();
        this._media?.spacer.destroy();
        this._media = null;
        const lm = grid.layout_manager;
        lm.n_columns = 2;
        [...this._macSaved].sort((a, b) => a[1].index - b[1].index).forEach(([item, saved]) => {
            grid.set_child_at_index(item, Math.min(saved.index, grid.get_n_children() - 1));
            const wide = /Slider|Brightness|Stream|SystemItem/.test(item.constructor.name);
            lm.child_set_property(grid, item, 'column-span', wide ? 2 : 1);
            saved.hidden.forEach(a => a.show());
            saved.tip?.destroy();
            saved.tip = null;
            if (saved.box)
                saved.box.x_align = saved.align;
            item.remove_style_class_name('mac-circle');
            item.style = null;
            item.set_width(-1);
        });
        this._macGrid = this._macSaved = null;
    }

    _styleQuickItem(item) {
        if (!item || item._macOwn)
            return;
        if (item.has_style_class_name?.('quick-settings-system-item')) {
            const box = item.child;
            if (!box)
                return;
            const blurSystemChild = child => {
                if (child?.has_style_class_name?.('power-item') ||
                    child?.has_style_class_name?.('icon-button'))
                    this._blurActor(child, QS_SYS_BLUR, QS_SYS_BRIGHT, QS_SYS_RADIUS, QS_SYS_SMOOTH, GLASS_PRESET.qs_sys);
            };
            box.get_children().forEach(blurSystemChild);
            this._connect(box, 'child-added', (_b, child) => blurSystemChild(child));
        } else if (item.has_style_class_name?.('quick-slider')) {
            this._blurActor(item, QS_SLIDER_BLUR, QS_SLIDER_BRIGHT, QS_SLIDER_RADIUS, QS_SLIDER_SMOOTH, GLASS_PRESET.qs_slider);
        } else if (item.has_style_class_name?.('quick-toggle') ||
                   item.has_style_class_name?.('quick-toggle-has-menu') ||
                   item.has_style_class_name?.('background-apps-quick-toggle')) {
            this._blurActor(item, QS_TOGGLE_BLUR, QS_TOGGLE_BRIGHT, QS_TOGGLE_RADIUS, QS_TOGGLE_SMOOTH, GLASS_PRESET.qs_toggle);
        } else if (item instanceof St.Widget) {
            this._blurActor(item, QS_CARD_BLUR, QS_CARD_BRIGHT, QS_CARD_RADIUS, QS_CARD_SMOOTH, GLASS_PRESET.qs_card);
        }

        if (item.menu?.box)
            this._blurActor(item.menu.box, MENU_RADIUS, MENU_BRIGHTNESS, MENU_CORNER_RADIUS, MENU_SMOOTH, GLASS_PRESET.menu);
    }

    _applyQuickSettings() {
        const qs = Main.panel.statusArea.quickSettings;
        const menu = qs?.menu;
        if (!menu?._grid)
            return;

        this._setBoxPointerRedirect(menu._boxPointer);
        this._macLayout(menu);
        menu._grid.get_children().forEach(item => this._styleQuickItem(item));

        if (!this._qsAttached) {
            this._qsAttached = true;
            this._connect(menu._grid, 'child-added', (_grid, item) => {
                if (item._macOwn)
                    return;
                this._styleQuickItem(item);
                this._macLayout(menu);
            });
        }
    }

    _splitQs() {
        const qs = Main.panel.statusArea.quickSettings;
        const src = qs?._indicators;
        if (!src || !qs.container?.get_parent())
            return;
        if (!this._qsSplit) {
            const box = new St.BoxLayout({
                style_class: 'panel-status-indicators-box frost-qs-icons',
                y_align: Clutter.ActorAlign.CENTER, y_expand: true,
            });
            const file = this.dir.get_child('control-center-symbolic.svg');
            const icon = new St.Icon({gicon: new Gio.FileIcon({file}), icon_size: 16, style_class: 'frost-cc-icon'});
            const batt = new St.BoxLayout({
                style_class: 'panel-status-indicators-box frost-qs-battery',
                y_align: Clutter.ActorAlign.CENTER, y_expand: true,
            });
            qs.container.get_parent().insert_child_below(box, qs.container);
            qs.container.get_parent().insert_child_above(batt, qs.container);
            qs.add_style_class_name('frost-cc');
            this._qsSplit = {box, batt, icon, moved: [], src};
        }
        const s = this._qsSplit;
        for (const c of src.get_children()) {
            if (c === s.icon)
                continue;
            src.remove_child(c);
            (c === qs._system ? s.batt : s.box).add_child(c);
            s.moved.push(c);
        }
        if (!s.icon.get_parent())
            src.add_child(s.icon);

        // keep order: icons | control-center pill | battery | clock (clock may have been inserted before the battery)
        try {
            const rb = qs.container.get_parent();
            const clock = Main.panel.statusArea.dateMenu?.container;
            if (clock?.get_parent() === rb && s.batt.get_parent() === rb &&
                rb.get_children().indexOf(clock) < rb.get_children().indexOf(s.batt))
                rb.set_child_above_sibling(clock, s.batt);
            if (rb.get_children().indexOf(s.batt) !== rb.get_children().indexOf(qs.container) + 1)
                rb.set_child_above_sibling(s.batt, qs.container);
        } catch (e) {
            console.error(`frost order: ${e}`);
        }
        this._setupBatteryIcon(qs);
    }

    _roundedPolyPath(cr, pts, radii) {
        const n = pts.length;
        for (let i = 0; i < n; i++) {
            const prev = pts[(i - 1 + n) % n];
            const curr = pts[i];
            const next = pts[(i + 1) % n];
            const r = radii[i] ?? 0.6;
            const v1x = prev[0] - curr[0];
            const v1y = prev[1] - curr[1];
            const v2x = next[0] - curr[0];
            const v2y = next[1] - curr[1];
            const len1 = Math.hypot(v1x, v1y) || 1;
            const len2 = Math.hypot(v2x, v2y) || 1;
            const d = Math.min(r, len1 * 0.42, len2 * 0.42);
            const sx = curr[0] + (v1x / len1) * d;
            const sy = curr[1] + (v1y / len1) * d;
            const ex = curr[0] + (v2x / len2) * d;
            const ey = curr[1] + (v2y / len2) * d;
            if (i === 0)
                cr.moveTo(sx, sy);
            else
                cr.lineTo(sx, sy);
            cr.curveTo(curr[0], curr[1], curr[0], curr[1], ex, ey);
        }
        cr.closePath();
    }

    _setupBatteryIcon(qs) {
        if (this._battUi)
            return;
        const sys = qs?._system;
        const ind = sys?._indicator;
        const pctLabel = sys?._percentageLabel;
        const toggle = sys?._systemItem?.powerToggle;
        if (!sys || !ind || !pctLabel || !toggle)
            return;

        const canvas = new St.DrawingArea({
            style_class: 'frost-battery-canvas',
            width: 28,
            height: 18,
            y_align: Clutter.ActorAlign.CENTER,
        });

        const state = {
            pct: 100,
            charging: false,
            present: true,
        };

        const sync = () => {
            const proxy = toggle._proxy;
            state.present = Boolean(toggle.visible && (proxy?.IsPresent ?? true));
            if (!state.present) {
                canvas.hide();
                ind.show();
                pctLabel.remove_style_class_name('frost-battery-pct');
                return;
            }
            state.pct = Math.max(0, Math.min(100, Number(proxy?.Percentage ?? 100)));
            const devState = proxy?.State ?? 0;
            state.charging =
                devState === UPower.DeviceState.CHARGING ||
                (devState === UPower.DeviceState.PENDING_CHARGE &&
                    Boolean(proxy?.ChargeThresholdEnabled));
            ind.hide();
            canvas.show();
            pctLabel.add_style_class_name('frost-battery-pct');
            // Always pop percentage out beside battery while charging
            pctLabel.visible = state.charging
                ? true
                : (sys._desktopSettings?.get_boolean('show-battery-percentage') ?? true);
            canvas.queue_repaint();
        };

        const roundedRect = (cr, x, y, w, h, r) => {
            const rr = Math.min(r, w / 2, h / 2);
            cr.newSubPath();
            cr.arc(x + w - rr, y + rr, rr, -Math.PI / 2, 0);
            cr.arc(x + w - rr, y + h - rr, rr, 0, Math.PI / 2);
            cr.arc(x + rr, y + h - rr, rr, Math.PI / 2, Math.PI);
            cr.arc(x + rr, y + rr, rr, Math.PI, 3 * Math.PI / 2);
            cr.closePath();
        };

        const repaintId = canvas.connect('repaint', area => {
            const cr = area.get_context();
            const [aw, ah] = area.get_surface_size();
            cr.setOperator(Cairo.Operator.CLEAR);
            cr.paint();
            cr.setOperator(Cairo.Operator.OVER);

            // Normalized 32x20 coordinate system matching the pill battery + spark geometry
            const sx = aw / 32;
            const sy = ah / 20;
            const k = Math.min(sx, sy);
            const ox = (aw - 32 * k) / 2;
            const oy = (ah - 20 * k) / 2;

            cr.save();
            cr.translate(ox, oy);
            cr.scale(k, k);

            const bx = 2.0, by = 3.5, bw = 24.0, bh = 13.0, br = 4.2;

            // Terminal cap on the right side (rounded dome wedge)
            cr.newSubPath();
            cr.moveTo(27.0, 7.15);
            cr.curveTo(28.35, 7.6, 28.85, 8.65, 28.85, 10.0);
            cr.curveTo(28.85, 11.35, 28.35, 12.4, 27.0, 12.85);
            cr.closePath();
            cr.setSourceRGBA(1, 1, 1, state.pct >= 98 || state.charging ? 0.92 : 0.42);
            cr.fill();

            // Battery pill body background track
            roundedRect(cr, bx, by, bw, bh, br);
            cr.setSourceRGBA(1, 1, 1, state.charging ? 0.34 : 0.30);
            cr.fill();

            // Live smooth fill inside the pill body
            const fillW = Math.max(br * 0.45, Math.min(bw, bw * (state.pct / 100)));
            if (state.pct > 0) {
                cr.save();
                roundedRect(cr, bx, by, bw, bh, br);
                cr.clip();
                const isLow = !state.charging && state.pct <= 20;
                if (isLow)
                    cr.setSourceRGBA(1.0, 0.27, 0.23, 0.95);
                else
                    cr.setSourceRGBA(1, 1, 1, 0.95);
                roundedRect(cr, bx, by, fillW, bh, state.pct >= 98 ? br : 2.0);
                cr.fill();
                cr.restore();
            }

            if (state.charging) {
                // Exact rounded tilted lightning spark matching the reference shape & radii
                const boltPts = [
                    [16.0, 1.8],   // top tip (above battery top edge)
                    [8.8, 10.9],   // mid-left outer elbow
                    [13.3, 10.9],  // mid-left inner bend
                    [11.9, 18.2],  // bottom tip (below battery bottom edge)
                    [19.2, 9.1],   // mid-right outer elbow
                    [14.7, 9.1],   // mid-right inner bend
                ];
                const boltRadii = [0.75, 0.95, 0.55, 0.75, 0.95, 0.55];

                // Transparent knockout cutout gap splitting left/right battery halves cleanly
                cr.setOperator(Cairo.Operator.CLEAR);
                this._roundedPolyPath(cr, boltPts, boltRadii);
                cr.setLineJoin(Cairo.LineJoin.ROUND);
                cr.setLineCap(Cairo.LineCap.ROUND);
                cr.setLineWidth(3.1);
                cr.strokePreserve();
                cr.fill();

                // Crisp solid white rounded spark
                cr.setOperator(Cairo.Operator.OVER);
                this._roundedPolyPath(cr, boltPts, boltRadii);
                cr.setSourceRGBA(1, 1, 1, 0.98);
                cr.fillPreserve();
                cr.setLineWidth(0.35);
                cr.stroke();
            }

            cr.restore();
            cr.$dispose();
        });

        const idx = sys.get_children().indexOf(pctLabel);
        if (idx >= 0)
            sys.insert_child_at_index(canvas, idx);
        else
            sys.add_child(canvas);

        const sigs = [];
        const watch = (obj, signal) => {
            if (obj?.connect)
                sigs.push([obj, obj.connect(signal, sync)]);
        };
        watch(toggle, 'notify::visible');
        watch(toggle, 'notify::gicon');
        watch(toggle, 'notify::title');
        watch(toggle._proxy, 'g-properties-changed');
        watch(sys._desktopSettings, 'changed::show-battery-percentage');

        this._battUi = {sys, ind, pctLabel, canvas, repaintId, sigs};
        sync();
    }

    _teardownBatteryIcon() {
        const b = this._battUi;
        if (!b)
            return;
        this._battUi = null;
        try {
            for (const [obj, id] of b.sigs) {
                try {
                    obj.disconnect(id);
                } catch (_e) {
                    // already destroyed
                }
            }
            if (b.repaintId)
                b.canvas.disconnect(b.repaintId);
            b.canvas.destroy();
            b.pctLabel.remove_style_class_name('frost-battery-pct');
            b.ind.show();
            b.sys._sync?.();
        } catch (e) {
            console.error(`frost battery teardown: ${e}`);
        }
    }

    _unsplitQs() {
        this._teardownBatteryIcon();
        const s = this._qsSplit;
        if (!s)
            return;
        this._qsSplit = null;
        try {
            for (const c of s.moved) {
                const p = c.get_parent();
                if (p === s.box || p === s.batt) {
                    p.remove_child(c);
                    s.src.add_child(c);
                }
            }
            s.icon.destroy();
            s.box.destroy();
            s.batt.destroy();
            Main.panel.statusArea.quickSettings?.remove_style_class_name('frost-cc');
        } catch (e) {
            console.error(`frost qs unsplit: ${e}`);
        }
    }

    // Every icon button in the right box gets the same 40x28 pill.
    // PanelMenu.ButtonBox sizes itself from its child + hpadding only (CSS width is ignored),
    // so we set the padding fields so that child + 2*padding == 40.
    _uniformButtons() {
        const clock = Main.panel.statusArea.dateMenu;
        const scale = St.ThemeContext.get_for_stage(global.stage).scale_factor;
        const target = 40 * scale;
        this._uniform ??= new Map();
        const fit = b => {
            try {
                const child = b.get_first_child();
                if (!child)
                    return;
                const [, w] = child.get_preferred_width(-1);
                const pad = Math.max(0, (target - w) / 2);
                if (Math.abs((b._minHPadding ?? -1) - pad) > 0.01 ||
                    Math.abs((b._natHPadding ?? -1) - pad) > 0.01) {
                    b._minHPadding = b._natHPadding = pad;
                    b.queue_relayout();
                }
            } catch (_e) {
                // actor going away
            }
        };
        for (const c of Main.panel._rightBox.get_children()) {
            const b = c.child;
            if (!b?.has_style_class_name?.('panel-button') || b === clock)
                continue;
            if (!this._uniform.has(b)) {
                b.add_style_class_name('frost-icon-btn');
                const id = b.connect('style-changed', () => fit(b));
                const did = b.connect('destroy', () => this._uniform?.delete(b));
                this._uniform.set(b, {id, did});
            }
            fit(b);
        }
    }

    _applyPanelMenus() {
        const qs = Main.panel.statusArea.quickSettings;
        for (const indicator of Object.values(Main.panel.statusArea)) {
            if (!indicator || indicator === qs || !indicator.menu?.box)
                continue;
            this._setBoxPointerRedirect(indicator.menu._boxPointer);
            const isDate = indicator === Main.panel.statusArea.dateMenu;
            this._blurActor(indicator.menu.box, MENU_RADIUS, MENU_BRIGHTNESS,
                isDate ? CAL_CORNER_RADIUS : MENU_CORNER_RADIUS,
                isDate ? CAL_SMOOTH : MENU_SMOOTH,
                isDate ? GLASS_PRESET.cal_events : GLASS_PRESET.menu);
            if (!this._menuHooked.has(indicator.menu)) {
                this._menuHooked.add(indicator.menu);
                this._connect(indicator.menu, 'open-state-changed', () => this._refresh());
            }
        }
        if (qs?.menu && !this._menuHooked.has(qs.menu)) {
            this._menuHooked.add(qs.menu);
            this._connect(qs.menu, 'open-state-changed', () => this._refresh());
        }
    }

    _findActor(root, test) {
        if (test(root))
            return root;
        for (const child of root.get_children()) {
            const found = this._findActor(child, test);
            if (found)
                return found;
        }
        return null;
    }

    _applyAppsIcon() {
        const dock = this._findActor(Main.layoutManager.uiGroup,
            a => a.name === 'dashtodockContainer');
        const icon = dock && this._findActor(dock,
            a => a instanceof St.Icon && a.has_style_class_name('show-apps-icon'));
        const path = `${GLib.get_home_dir()}/.local/share/icons/MacTahoe/apps/scalable/view-app-grid.svg`;
        if (!icon || icon.gicon?.to_string() === path)
            return;
        icon.gicon = new Gio.FileIcon({file: Gio.File.new_for_path(path)});
        icon.set_style('padding: 0;');
    }

    _applyDock() {
        this._applyAppsIcon();
        const ui = Main.layoutManager.uiGroup;
        if (this._dockBlur) {
            const top = this._dockTop;
            if (top.get_parent() === ui)
                ui.set_child_below_sibling(this._dockBlur, top);
            return true;
        }
        const dock = this._findActor(ui, a => a.name === 'dashtodockContainer');
        const bg = dock && this._findActor(dock,
            a => a.has_style_class_name?.('dash-background'));
        if (!bg)
            return false;
        let top = dock;
        while (top.get_parent() && top.get_parent() !== ui)
            top = top.get_parent();
        if (top.get_parent() !== ui)
            return false;

        // The blur lives outside the dock's clipped slide container, under the dock
        const blur = new St.Widget({name: 'frost-dock-blur'});
        const effect = makeBlur(DOCK_RADIUS, DOCK_BRIGHTNESS, DOCK_CORNER_RADIUS, DOCK_SMOOTH, 1.0, GLASS_PRESET.dock);
        if (!effect)
            return false;
        blur.add_effect(effect);
        ui.insert_child_below(blur, top);

        let last = '';
        const follow = () => {
            const [x, y] = bg.get_transformed_position();
            const [w, h] = bg.get_transformed_size();
            const show = bg.mapped && top.visible && w > 0 && h > 0 && Number.isFinite(x + y);
            const key = show ? [x, y, w, h].map(Math.round).join() : 'hidden';
            if (key === last)
                return;
            last = key;
            blur.visible = show;
            if (show) {
                blur.set_position(Math.round(x), Math.round(y));
                blur.set_size(Math.round(w), Math.round(h));
            }
        };
        this._dockPaintId = global.stage.connect('before-paint', follow);
        this._dockIds = [bg.connect('destroy', () => this._removeDock())];
        this._dockBlur = blur;
        this._dockBg = bg;
        this._dockTop = top;
        follow();
        console.log('frost: dock blur attached');
        return true;
    }

    _removeDock() {
        const bg = this._dockBg;
        const blur = this._dockBlur;
        this._dockBg = this._dockBlur = this._dockTop = null;
        if (this._dockPaintId)
            global.stage.disconnect(this._dockPaintId);
        this._dockPaintId = 0;
        if (!bg || !blur)
            return;
        try {
            this._dockIds.forEach(id => bg.disconnect(id));
        } catch (_e) {
            // dock already gone
        }
        blur.destroy();
    }

    _setupOverviewBg() {
        this._teardownOverviewBg();
        const og = Main.layoutManager.overviewGroup;
        if (!og)
            return;

        const settings = new Gio.Settings({schema_id: 'org.gnome.desktop.background'});
        const getUri = () => {
            const scheme = new Gio.Settings({schema_id: 'org.gnome.desktop.interface'}).get_string('color-scheme');
            const key = scheme === 'prefer-dark' ? 'picture-uri-dark' : 'picture-uri';
            return settings.get_string(key) || settings.get_string('picture-uri') || '';
        };

        const group = new Clutter.Actor({name: 'frost-overview-bg', reactive: false});
        const blurLayer = new Clutter.Actor({name: 'frost-overview-blur-layer', reactive: false});
        const updateWall = () => {
            if (blurLayer.get_parent() === group)
                group.remove_child(blurLayer);
            group.destroy_all_children();
            blurLayer.destroy_all_children();
            const uri = getUri();
            if (!uri)
                return;
            for (const m of Main.layoutManager.monitors) {
                // Opaque sharp wallpaper base (always clears framebuffer; visible when blur fades out)
                group.add_child(new St.Widget({
                    reactive: false,
                    x: m.x,
                    y: m.y,
                    width: m.width,
                    height: m.height,
                    style: `background-image: url("${uri}"); background-size: cover; background-position: center;`,
                }));
                // Cached frosted wallpaper + subtle dark tint (cross-fades 1:1 with 3-finger gesture)
                const wall = new St.Widget({
                    reactive: false,
                    x: m.x,
                    y: m.y,
                    width: m.width,
                    height: m.height,
                    style: `background-image: url("${uri}"); background-size: cover; background-position: center;`,
                });
                wall.add_effect(new Shell.BlurEffect({
                    radius: 36,
                    brightness: 0.72,
                    mode: Shell.BlurMode.ACTOR,
                }));
                blurLayer.add_child(wall);
                blurLayer.add_child(new St.Widget({
                    reactive: false,
                    x: m.x,
                    y: m.y,
                    width: m.width,
                    height: m.height,
                    style: 'background-color: rgba(0, 0, 0, 0.25);',
                }));
            }
            group.add_child(blurLayer);
        };
        updateWall();

        const syncOpacity = () => {
            const adj = Main.overview._overview?._controls?._stateAdjustment;
            const v = adj ? Math.max(0, Math.min(1, adj.value)) : (Main.overview.visible ? 1 : 0);
            blurLayer.opacity = Math.round(v * 255);
        };
        const adj = Main.overview._overview?._controls?._stateAdjustment;
        this._overviewAdj = adj ?? null;
        this._overviewAdjId = adj ? adj.connect('notify::value', syncOpacity) : 0;
        this._overviewBgSettings = settings;
        this._overviewBgSettingsId = settings.connect('changed', updateWall);
        this._overviewMonitorsId = Main.layoutManager.connect('monitors-changed', updateWall);
        og.insert_child_at_index(group, 0);
        this._overviewBgGroup = group;
        syncOpacity();
    }

    _teardownOverviewBg() {
        if (this._overviewMonitorsId) {
            Main.layoutManager.disconnect(this._overviewMonitorsId);
            this._overviewMonitorsId = 0;
        }
        if (this._overviewAdjId && this._overviewAdj) {
            try { this._overviewAdj.disconnect(this._overviewAdjId); } catch (_e) { /* gone */ }
        }
        this._overviewAdj = null;
        this._overviewAdjId = 0;
        if (this._overviewBgSettingsId && this._overviewBgSettings) {
            try { this._overviewBgSettings.disconnect(this._overviewBgSettingsId); } catch (_e) { /* gone */ }
        }
        this._overviewBgSettings = null;
        this._overviewBgSettingsId = 0;
        this._overviewBgGroup?.destroy();
        this._overviewBgGroup = null;
    }

    disable() {
        this._teardownOverviewBg();
        this._injections?.clear();
        this._injections = null;
        this._folderBlurs?.forEach((effect, card) => card.remove_effect(effect));
        this._folderBlurs = null;
        Main.setThemeStylesheet(null);
        Main.loadTheme();
        for (const [b, {id, did}] of this._uniform ?? []) {
            try {
                b.disconnect(id);
                b.disconnect(did);
                b.remove_style_class_name('frost-icon-btn');
                b._onStyleChanged?.(b);
                b.queue_relayout();
            } catch (_e) {
                // already destroyed
            }
        }
        this._uniform = null;
        this._unsplitQs();
        this._macRestore();
        if (this._panelCss)
            St.ThemeContext.get_for_stage(global.stage).get_theme().unload_stylesheet(this._panelCss);
        this._panelCss = null;

        if (this._shellTimer)
            GLib.source_remove(this._shellTimer);
        this._shellTimer = 0;
        if (this._idleTimer)
            GLib.source_remove(this._idleTimer);
        this._idleTimer = 0;
        if (this._refreshId)
            GLib.source_remove(this._refreshId);
        this._refreshId = 0;

        for (const [obj, id] of this._signals) {
            try {
                obj.disconnect(id);
            } catch (_e) {
                // already destroyed
            }
        }
        this._signals = [];

        for (const [actor, {effect, destroyId}] of this._actorBlurs) {
            try {
                actor.disconnect(destroyId);
                actor.remove_effect(effect);
            } catch (_e) {
                // already destroyed
            }
        }
        this._actorBlurs.clear();

        for (const [bp, redirect] of this._redirects) {
            try {
                bp.set_offscreen_redirect(redirect);
            } catch (_e) {
                // already destroyed
            }
        }
        this._redirects.clear();

        this._removeDock();
        this._qsAttached = false;
        global.window_manager.disconnect(this._mapId);
        global.window_manager.disconnect(this._closeId);
        for (const actor of [...this._windows.keys()])
            this._remove(actor);
        this._windows = null;
    }

    _add(actor) {
        const win = actor.meta_window;
        if (!win || this._windows.has(actor) || !TYPES.includes(win.get_window_type()) ||
            !APPS.test(win.get_wm_class() ?? ''))
            return;

        const blur = new St.Widget();
        const winCorner = cornerFor(win);
        const effect = makeBlur(RADIUS, BRIGHTNESS, winCorner, CORNER_SMOOTHING, winCorner > 0 ? 1.0 : 0, GLASS_PRESET.window);
        if (effect)
            blur.add_effect(effect);
        actor.insert_child_at_index(blur, 0);

        const fit = () => {
            const frame = win.get_frame_rect();
            const buffer = win.get_buffer_rect();
            const r = cornerFor(win);
            blur.set_position(frame.x - buffer.x, frame.y - buffer.y);
            blur.set_size(frame.width, frame.height);
            setCorner(effect, r, CORNER_SMOOTHING);
            try {
                if (Blur && effect instanceof Blur.BlurEffect && hasSmoothing)
                    effect.liquid_glass = r > 0 ? 1.0 : 0;
            } catch (_e) {
                // plain blur
            }
        };
        fit();

        const damageId = actor.connect('damaged', () => blur.queue_redraw());

        this._windows.set(actor, {
            damageId,
            win,
            blur,
            sizeId: win.connect('size-changed', fit),
            destroyId: actor.connect('destroy', () => this._remove(actor, true)),
        });
    }

    _remove(actor, destroyed = false) {
        const data = this._windows.get(actor);
        if (!data)
            return;
        data.win.disconnect(data.sizeId);
        if (!destroyed) {
            actor.disconnect(data.destroyId);
            actor.disconnect(data.damageId);
            data.blur.destroy();
        }
        this._windows.delete(actor);
    }
}
