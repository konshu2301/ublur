#!/usr/bin/env python3
"""Local HTTP bridge for liquid-glass-studio.html — applies tweaks live to PC."""
import http.server
import json
import math
import os
import re
import shutil
import subprocess
import tempfile
import webbrowser
from pathlib import Path

HOME = Path.home()
REPO_DIR = Path(__file__).resolve().parent.parent
STUDIO_HTML = REPO_DIR / "tools/liquid-glass-studio.html"

LIVE_EXT = HOME / ".local/share/gnome-shell/extensions/frost@tonikroos"
LIVE_SHADER = LIVE_EXT / "blur-src/src/rounded-blur-effect.c"
LIVE_EXT_JS = LIVE_EXT / "extension.js"
LIVE_PANEL_CSS = LIVE_EXT / "panel.css"
LIVE_GTK4_CSS = HOME / ".config/gtk-4.0/gtk-Light.css"
if not LIVE_GTK4_CSS.exists():
    LIVE_GTK4_CSS = HOME / ".config/gtk-4.0/gtk.css"

SYNC_PAIRS = [
    (LIVE_SHADER, REPO_DIR / "extensions/frost@tonikroos/blur-src/src/rounded-blur-effect.c"),
    (LIVE_EXT_JS, REPO_DIR / "extensions/frost@tonikroos/extension.js"),
    (LIVE_PANEL_CSS, REPO_DIR / "extensions/frost@tonikroos/panel.css"),
    (LIVE_GTK4_CSS, REPO_DIR / "gtk/gtk-4.0/gtk-Light.css"),
]


def apply_to_pc(payload):
    logs = []
    active = payload.get("set") or {}
    sets = payload.get("sets") or {}

    # 1. Regenerate k_glass_presets[] in rounded-blur-effect.c (Classic + Figma Glass mode)
    preset_order = [
        "qs_media", "qs_slider", "qs_toggle", "qs_sys", "qs_card",
        "dock", "window", "menu", "modal", "folder",
        "switcher", "notif", "osd", "cal_events",
    ]
    if LIVE_SHADER.exists() and sets:
        s = LIVE_SHADER.read_text()
        lines = ["static const FbGlassPreset k_glass_presets[] = {"]
        for idx, pid in enumerate(preset_order):
            p = sets.get(pid) or active or {}
            hx = (p.get("tintColor") or "#ffffff").lstrip("#")
            try:
                tr, tg, tb = int(hx[0:2], 16) / 255.0, int(hx[2:4], 16) / 255.0, int(hx[4:6], 16) / 255.0
            except Exception:
                tr, tg, tb = 1.0, 1.0, 1.0
            ta = float(p.get("tintAlpha", 0.04))
            is_f = bool(p.get("figmaMode", False))
            f_ang = float(p.get("figmaLightAngle", -45.0))
            f_int = float(p.get("figmaLightIntensity", 60.0)) / 100.0
            f_ref = float(p.get("figmaRefraction", 100.0)) / 100.0
            f_dep = float(p.get("figmaDepth", 48.0))
            f_dsp = float(p.get("figmaDispersion", 100.0)) / 100.0
            f_fr = float(p.get("figmaFrost", 0.0)) * 0.24
            f_spl = float(p.get("figmaSplay", 0.0)) / 100.0
            frost = f_fr if is_f else float(p.get("frost", 4.0))
            u_col = 0.0 if p.get("uMode") == "black" else 1.0
            l_col = 0.0 if p.get("lMode") == "black" else 1.0
            lines.append(f"  /* {idx:2d}: {pid} */")
            lines.append(
                "  { "
                f"{frost:.2f}f, "
                f"{{ {float(p.get('depthRatio', 0.42)):.3f}f, {float(p.get('maxDepth', 42.0)):.2f}f, {float(p.get('slopePow', 4.10)):.3f}f, {float(p.get('slopeGain', 1.02)):.3f}f }}, "
                f"{{ {float(p.get('thick', 140.0)):.2f}f, {float(p.get('iorCenter', 1.63)):.4f}f, {float(p.get('iorSpread', 0.30)) / 6.0:.5f}f, {frost:.2f}f }}, "
                f"{{ {tr:.4f}f, {tg:.4f}f, {tb:.4f}f, {ta:.3f}f }}, "
                f"{{ {float(p.get('whiteRim', 0.46)):.3f}f, {max(0.2, float(p.get('whiteRimWidth', 1.0))):.3f}f, {max(0.001, float(p.get('whiteRimSpread', 0.73))):.3f}f, {float(p.get('prismTint', 0.12)):.3f}f }}, "
                f"{{ {float(p.get('blackRim', 0.16)):.3f}f, {max(0.2, float(p.get('blackRimWidth', 1.15))):.3f}f, {max(0.0, float(p.get('blackRimSpread', 1.10))):.3f}f, 0.0f }}, "
                f"{{ {float(p.get('uX', -7.0)):.2f}f, {float(p.get('uY', 42.0)):.2f}f, {max(0.5, float(p.get('uBlur', 70.0))) * 0.5:.2f}f, {float(p.get('uSpread', -41.0)):.2f}f }}, "
                f"{{ {u_col:.1f}f, {float(p.get('uAlpha', 0.0)):.3f}f, 0.0f, 0.0f }}, "
                f"{{ {float(p.get('lX', 2.0)):.2f}f, {float(p.get('lY', -40.0)):.2f}f, {max(0.5, float(p.get('lBlur', 42.0))) * 0.5:.2f}f, {float(p.get('lSpread', -43.0)):.2f}f }}, "
                f"{{ {l_col:.1f}f, {float(p.get('lAlpha', 0.0)):.3f}f, 0.0f, 0.0f }}, "
                f"{{ {1.0 if is_f else 0.0:.1f}f, {f_ang:.1f}f, {f_int:.3f}f, {f_spl:.3f}f }}, "
                f"{{ {f_dep:.2f}f, {f_ref:.3f}f, {f_dsp:.3f}f, {f_fr:.2f}f }} "
                "},"
            )
        lines.append("};")
        s_new, n = re.subn(
            r"static const FbGlassPreset k_glass_presets\[\]\s*=\s*\{.*?\n\};",
            "\n".join(lines),
            s,
            flags=re.S,
        )
        if n != 1:
            return False, f"Failed to update k_glass_presets[] (matched {n})"
        LIVE_SHADER.write_text(s_new)
        logs.append("Updated k_glass_presets[] in rounded-blur-effect.c")

    # 2. Update extension.js per-set constants
    if LIVE_EXT_JS.exists() and sets:
        js = LIVE_EXT_JS.read_text()
        mapping = [
            ("window", "r", "CORNER_RADIUS", "{:.0f}"),
            ("window", "smooth", "CORNER_SMOOTHING", "{:.2f}"),
            ("window", "bright", "BRIGHTNESS", "{:.2f}"),
            ("dock", "r", "DOCK_CORNER_RADIUS", "{:.0f}"),
            ("dock", "bright", "DOCK_BRIGHTNESS", "{:.2f}"),
            ("qs_media", "r", "QS_MEDIA_RADIUS", "{:.0f}"),
            ("qs_media", "smooth", "QS_MEDIA_SMOOTH", "{:.2f}"),
            ("qs_media", "frost", "QS_MEDIA_BLUR", "{:.0f}"),
            ("qs_media", "bright", "QS_MEDIA_BRIGHT", "{:.2f}"),
            ("qs_slider", "r", "QS_SLIDER_RADIUS", "{:.0f}"),
            ("qs_slider", "smooth", "QS_SLIDER_SMOOTH", "{:.2f}"),
            ("qs_slider", "frost", "QS_SLIDER_BLUR", "{:.0f}"),
            ("qs_slider", "bright", "QS_SLIDER_BRIGHT", "{:.2f}"),
            ("qs_toggle", "r", "QS_TOGGLE_RADIUS", "{:.0f}"),
            ("qs_toggle", "smooth", "QS_TOGGLE_SMOOTH", "{:.2f}"),
            ("qs_toggle", "frost", "QS_TOGGLE_BLUR", "{:.0f}"),
            ("qs_toggle", "bright", "QS_TOGGLE_BRIGHT", "{:.2f}"),
            ("qs_sys", "r", "QS_SYS_RADIUS", "{:.0f}"),
            ("qs_sys", "smooth", "QS_SYS_SMOOTH", "{:.2f}"),
            ("qs_sys", "frost", "QS_SYS_BLUR", "{:.0f}"),
            ("qs_sys", "bright", "QS_SYS_BRIGHT", "{:.2f}"),
            ("qs_card", "r", "QS_CARD_RADIUS", "{:.0f}"),
            ("qs_card", "smooth", "QS_CARD_SMOOTH", "{:.2f}"),
            ("qs_card", "frost", "QS_CARD_BLUR", "{:.0f}"),
            ("qs_card", "bright", "QS_CARD_BRIGHT", "{:.2f}"),
            ("menu", "r", "MENU_CORNER_RADIUS", "{:.0f}"),
            ("menu", "bright", "MENU_BRIGHTNESS", "{:.2f}"),
            ("folder", "r", "FOLDER_RADIUS", "{:.0f}"),
            ("switcher", "r", "SWITCHER_RADIUS", "{:.0f}"),
            ("notif", "r", "NOTIF_RADIUS", "{:.0f}"),
            ("osd", "r", "OSD_RADIUS", "{:.0f}"),
        ]
        for sid, key, const_name, fmt in mapping:
            if sid in sets and key in sets[sid]:
                val = fmt.format(float(sets[sid][key]))
                js = re.sub(rf"(const {const_name} = )[0-9.]+(;)", rf"\g<1>{val}\g<2>", js)
        LIVE_EXT_JS.write_text(js)
        logs.append("Updated extension.js")

    # 3. Update panel.css dock drop shadow
    dock = sets.get("dock") or active
    if LIVE_PANEL_CSS.exists() and dock:
        css = LIVE_PANEL_CSS.read_text()
        css = re.sub(
            r"box-shadow:\s*0\s+-?[0-9]+px\s+[0-9]+px\s+-?[0-9]+px\s+rgba\(0,\s*0,\s*0,\s*[0-9.]+\)",
            f"box-shadow: 0 {int(dock.get('shadowY', 5))}px {int(dock.get('shadowBlur', 33))}px {int(dock.get('shadowSpread', -16))}px rgba(0, 0, 0, {float(dock.get('shadowAlpha', 0.07)):.2f})",
            css,
        )
        LIVE_PANEL_CSS.write_text(css)
        logs.append("Updated panel.css")

    # 4. Update GTK4 window CSD radius
    win = sets.get("window")
    if LIVE_GTK4_CSS.exists() and win and "r" in win:
        gcss = LIVE_GTK4_CSS.read_text()
        r = int(round(float(win["r"]) + 4))
        gcss = re.sub(
            r"(window\.csd:not\(\.maximized\):not\(\.fullscreen\):not\(\.tiled\)\s*\{\s*border-radius:\s*)[0-9]+(px;)",
            rf"\g<1>{r}\g<2>",
            gcss,
        )
        gcss = re.sub(
            r"(border-top-left-radius:\s*)[0-9]+(px;\s*border-top-right-radius:\s*)[0-9]+(px;)",
            rf"\g<1>{r}\g<2>{r}\g<3>",
            gcss,
        )
        LIVE_GTK4_CSS.write_text(gcss)
        logs.append(f"Updated {LIVE_GTK4_CSS.name} ({r}px)")

    # 5. Rebuild & install FrostBlur
    with tempfile.TemporaryDirectory() as bdir:
        res = subprocess.run(
            ["bash", "-lc",
             f'meson setup "{bdir}" "{LIVE_EXT}/blur-src" --prefix="{LIVE_EXT}/blur" --libdir=lib && '
             f'ninja -C "{bdir}" && ninja -C "{bdir}" install'],
            capture_output=True, text=True,
        )
        if res.returncode != 0:
            return False, "\n".join(logs) + "\nBUILD FAILED:\n" + res.stderr + res.stdout
        logs.append("FrostBlur rebuilt & installed")

    # 6. Sync back to ublur repo (no commit)
    for src, dst in SYNC_PAIRS:
        if src.exists() and dst.parent.exists():
            shutil.copy2(src, dst)
    logs.append("Synced into ublur repo")
    return True, "\n".join(logs)


class Handler(http.server.BaseHTTPRequestHandler):
    def _json(self, code, payload):
        body = json.dumps(payload).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        body = STUDIO_HTML.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        if self.path == "/api/apply":
            length = int(self.headers.get("Content-Length", "0"))
            payload = json.loads(self.rfile.read(length).decode())
            ok, log = apply_to_pc(payload)
            return self._json(200 if ok else 500, {"ok": ok, "log": log})
        self._json(404, {"error": "not found"})

    def log_message(self, *_args):
        pass


if __name__ == "__main__":
    port = int(os.environ.get("UBLUR_PORT", "8765"))
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)
    url = f"http://127.0.0.1:{port}"
    print(f"Liquid Glass Studio live bridge: {url}")
    if not os.environ.get("UBLUR_NO_BROWSER"):
        webbrowser.open(url)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
