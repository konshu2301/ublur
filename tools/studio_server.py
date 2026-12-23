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

    # 1. Update FrostBlur shader from active set optics
    if LIVE_SHADER.exists() and active:
        s = LIVE_SHADER.read_text()
        ior_c = float(active.get("iorCenter", 1.63))
        ior_sp = float(active.get("iorSpread", 0.30))
        taps = [ior_c + ior_sp * (i - 3) / 6.0 for i in range(7)]

        hx = (active.get("tintColor") or "#ffffff").lstrip("#")
        try:
            tr, tg, tb = int(hx[0:2], 16) / 255.0, int(hx[2:4], 16) / 255.0, int(hx[4:6], 16) / 255.0
        except Exception:
            tr, tg, tb = 1.0, 1.0, 1.0
        ta = float(active.get("tintAlpha", 0.04))

        w_rim = float(active.get("whiteRim", 0.46))
        w_wid = max(0.2, float(active.get("whiteRimWidth", 1.0)))
        w_sp = max(0.001, float(active.get("whiteRimSpread", 0.73)))
        prism = float(active.get("prismTint", 0.12))

        b_rim = float(active.get("blackRim", 0.16))
        b_wid = max(0.2, float(active.get("blackRimWidth", 1.15)))
        b_sp = float(active.get("blackRimSpread", 1.10))

        u_col = 0.0 if active.get("uMode") == "black" else 1.0
        u_alpha = float(active.get("uAlpha", 0.21))
        u_x = float(active.get("uX", -7.0))
        u_y = float(active.get("uY", 42.0))
        u_half_b = max(0.5, float(active.get("uBlur", 70.0))) * 0.5
        u_sp = float(active.get("uSpread", -41.0))

        l_col = 0.0 if active.get("lMode") == "black" else 1.0
        l_alpha = float(active.get("lAlpha", 0.22))
        l_x = float(active.get("lX", 2.0))
        l_y = float(active.get("lY", -40.0))
        l_half_b = max(0.5, float(active.get("lBlur", 42.0))) * 0.5
        l_sp = float(active.get("lSpread", -43.0))

        subs = [
            (r"(#define FB_FROST_RADIUS\s+)[0-9.]+f", rf"\g<1>{float(active.get('frost', 4.0)):.2f}f"),
            (r"(halfMin \* )[0-9.]+(,\s*2\.0,\s*min\(halfMin,\s*)[0-9.]+(\))",
             rf"\g<1>{float(active.get('depthRatio', 0.42)):.2f}\g<2>{float(active.get('maxDepth', 42)):.1f}\g<3>"),
            (r"(pow\(1\.0 - u,\s*)[0-9.]+(\))", rf"\g<1>{float(active.get('slopePow', 4.10)):.2f}\g<2>"),
            (r"(n2 \* rInv \* )[0-9.]+", rf"\g<1>{float(active.get('slopeGain', 1.02)):.2f}"),
            (r"(scale = \()[0-9.]+( \* u_glass\))", rf"\g<1>{float(active.get('thick', 140)):.1f}\g<2>"),
            (r"(mix\(col, vec3\()[0-9., ]+(\) \* a, )[0-9.]+( \* u_glass\))",
             rf"\g<1>{tr:.3f}, {tg:.3f}, {tb:.3f}\g<2>{ta:.2f}\g<3>"),
            (r"(float wRim = \(1\.0 - smoothstep\(0\.0, )[0-9.]+(, abs\(dist \+ )[0-9.]+(\)\)\) \* )[0-9.]+",
             rf"\g<1>{w_wid:.2f}\g<2>{w_wid * 0.5:.2f}\g<3>{w_rim:.2f}"),
            (r"(1\.0 - abs\(n2\.y\)\) / )[0-9.]+", rf"\g<1>{w_sp:.3f}"),
            (r"(1\.0 \+ )[0-9.]+( \* n2\.x, 1\.0, 1\.0 - )[0-9.]+( \* n2\.x)",
             rf"\g<1>{prism:.2f}\g<2>{prism:.2f}\g<3>"),
            (r"(float sdU = fb_sd_round_rect\(lp - vec2\()-?[0-9.]+,\s*-?[0-9.]+(\), halfS - vec2\()-?[0-9.]+(\), max\(0\.0, rEff [+-] )[0-9.]+(\)\);)",
             rf"\g<1>{u_x:.1f}, {u_y:.1f}\g<2>{u_sp:.1f}\g<3>{abs(u_sp):.1f}\g<4>"),
            (r"(float mU = smoothstep\(-)[0-9.]+,\s*[0-9.]+(, sdU\) \* )[0-9.]+",
             rf"\g<1>{u_half_b:.1f}, {u_half_b:.1f}\g<2>{u_alpha:.2f}"),
            (r"(col = mix\(col, vec3\()[0-9.]+(\), mU\);)",
             rf"\g<1>{u_col:.1f}\g<2>"),
            (r"(float sdL = fb_sd_round_rect\(lp - vec2\()-?[0-9.]+,\s*-?[0-9.]+(\), halfS - vec2\()-?[0-9.]+(\), max\(0\.0, rEff [+-] )[0-9.]+(\)\);)",
             rf"\g<1>{l_x:.1f}, {l_y:.1f}\g<2>{l_sp:.1f}\g<3>{abs(l_sp):.1f}\g<4>"),
            (r"(float mL = smoothstep\(-)[0-9.]+,\s*[0-9.]+(, sdL\) \* )[0-9.]+",
             rf"\g<1>{l_half_b:.1f}, {l_half_b:.1f}\g<2>{l_alpha:.2f}"),
            (r"(col = mix\(col, vec3\()[0-9.]+(\) \* a, mL\);)",
             rf"\g<1>{l_col:.1f}\g<2>"),
            (r"(float bDist = abs\(dist - )[0-9.]+( \* 0\.25\);)", rf"\g<1>{b_wid:.2f}\g<2>"),
            (r"(float bCore = 1\.0 - smoothstep\(0\.0, )[0-9.]+(, bDist\);)", rf"\g<1>{b_wid:.2f}\g<2>"),
            (r"(float bEdge = 1\.0 - smoothstep\(0\.0, )[0-9.]+(, bDist\);)", rf"\g<1>{b_wid + b_sp:.2f}\g<2>"),
            (r"(float bRim = mix\(bCore, bEdge, 0\.55\) \* )[0-9.]+", rf"\g<1>{b_rim:.2f}"),
        ]
        for idx, ior_val in enumerate(taps):
            subs.append((rf"(off{idx} = refract\(I, N, 1\.0 / )[0-9.]+(\))", rf"\g<1>{ior_val:.4f}\g<2>"))
        for pat, rep in subs:
            s = re.sub(pat, rep, s)
        LIVE_SHADER.write_text(s)
        logs.append("Updated rounded-blur-effect.c")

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
