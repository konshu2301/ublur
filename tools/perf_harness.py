#!/usr/bin/env python3
"""Performance harness for ublur / frost@tonikroos (FrostBlur + GNOME Shell).

Usage:
    python3 tools/perf_harness.py --help
    python3 tools/validate_presets.py && python3 tools/shader_check.py
"""
import argparse
import json
import os
import re
import subprocess
import time
from pathlib import Path

EXT_DIR = Path.home() / ".local/share/gnome-shell/extensions/frost@tonikroos"
C_SRC = EXT_DIR / "blur-src/src/rounded-blur-effect.c"
REPO_C_SRC = Path("/home/tonikroos/ublur/extensions/frost@tonikroos/blur-src/src/rounded-blur-effect.c")

ELEMENT_SIZES = [
    ("qs_media", 160, 160, 35),
    ("qs_slider", 336, 72, 27),
    ("qs_toggle", 160, 72, 36),
    ("qs_sys", 52, 52, 26),
    ("qs_card", 160, 72, 22),
    ("dock", 620, 74, 32),
    ("window", 560, 380, 29),
    ("menu", 320, 260, 24),
    ("modal", 420, 190, 24),
    ("folder", 520, 420, 64),
    ("switcher", 520, 130, 26),
    ("notif", 380, 96, 27),
    ("osd", 260, 100, 40),
    ("cal_events", 280, 68, 18),
]


def sample_gnome_shell(seconds: float, interval: float = 0.25) -> dict:
    try:
        pid = subprocess.check_output(["pgrep", "-x", "gnome-shell"], text=True).strip().splitlines()[0]
    except Exception:
        return {"error": "gnome-shell not found"}

    def read_stat():
        with open(f"/proc/{pid}/stat", "r") as f:
            parts = f.read().split()
        utime = int(parts[13])
        stime = int(parts[14])
        threads = int(parts[19])
        rss_pages = int(parts[23])
        return utime + stime, threads, rss_pages

    clk = os.sysconf(os.sysconf_names["SC_CLK_TCK"])
    page_mb = os.sysconf(os.sysconf_names["SC_PAGE_SIZE"]) / (1024 * 1024)

    cpu_samples = []
    rss_samples = []
    prev_ticks, threads, rss_pages = read_stat()
    prev_t = time.monotonic()
    deadline = prev_t + seconds
    while time.monotonic() < deadline:
        time.sleep(interval)
        cur_ticks, threads, rss_pages = read_stat()
        cur_t = time.monotonic()
        dt = max(cur_t - prev_t, 1e-6)
        cpu_pct = ((cur_ticks - prev_ticks) / clk) / dt * 100.0
        cpu_samples.append(cpu_pct)
        rss_samples.append(rss_pages * page_mb)
        prev_ticks, prev_t = cur_ticks, cur_t

    return {
        "pid": int(pid),
        "threads": threads,
        "cpu_avg_pct": round(sum(cpu_samples) / max(len(cpu_samples), 1), 2),
        "cpu_max_pct": round(max(cpu_samples) if cpu_samples else 0.0, 2),
        "rss_avg_mb": round(sum(rss_samples) / max(len(rss_samples), 1), 1),
        "rss_max_mb": round(max(rss_samples) if rss_samples else 0.0, 1),
        "samples": len(cpu_samples),
    }


def audit_shader(path: Path) -> dict:
    text = path.read_text()
    downscale_m = re.search(r"#define\s+FB_RAW_DOWNSCALE\s+([0-9.]+f?)", text)
    downscale = float(downscale_m.group(1).rstrip("f")) if downscale_m else None
    tex_taps = len(re.findall(r"texture2D\s*\(", text))
    blur_nodes = len(re.findall(r"clutter_blur_node_new\s*\(", text))
    has_flat_fast = "/* Flat center:" in text
    has_zero_blur_bypass = "frost_r > 0.01f" in text
    has_disp_fast = "f_disp < 0.001" in text
    # Count ublur-enabled presets in k_glass_presets
    presets_block = re.search(r"k_glass_presets\s*\[.*?\]\s*=\s*\{(.*?)\n\};", text, re.S)
    ublur_enabled = 0
    total_presets = 0
    if presets_block:
        body = presets_block.group(1)
        rows = re.findall(r"/\*\s*\d+:.*?\*/\s*\{([^\n]+)\}", body)
        total_presets = len(rows)
        ublur_enabled = 0
        for r in rows:
            braces = re.findall(r"\{([^{}]+)\}", r)
            if len(braces) >= 2 and braces[-2].strip().startswith("1.0f"):
                ublur_enabled += 1
    return {
        "path": str(path),
        "fb_raw_downscale": downscale,
        "shader_texture2d_sites": tex_taps,
        "clutter_blur_node_sites": blur_nodes,
        "flat_center_fast_path": has_flat_fast,
        "zero_blur_bypass": has_zero_blur_bypass,
        "ublur_1tap_dispersion_fast_path": has_disp_fast,
        "total_presets": total_presets,
        "ublur_enabled_presets": ublur_enabled,
        "classic_enabled_presets": total_presets - ublur_enabled,
    }


def compute_pixel_workload(depth_ratio: float = 0.42, max_depth: float = 42.0, downscale: float = 1.0) -> dict:
    total_px = 0
    rim_px = 0
    per_el = []
    for name, w, h, r in ELEMENT_SIZES:
        px = w * h
        half_min = min(w, h) * 0.5
        depth = max(2.0, min(half_min * depth_ratio, min(half_min, max_depth)))
        iw = max(0.0, w - 2.0 * depth)
        ih = max(0.0, h - 2.0 * depth)
        flat = iw * ih
        rim = max(0.0, px - flat)
        total_px += px
        rim_px += rim
        per_el.append({
            "id": name,
            "size": f"{w}x{h}",
            "pixels": px,
            "depth_px": round(depth, 1),
            "rim_ratio_pct": round(rim / px * 100.0, 1),
            "blur_fbo_px": int(px / (downscale * downscale)),
        })
    return {
        "total_element_pixels": total_px,
        "total_rim_pixels": int(rim_px),
        "rim_share_pct": round(rim_px / total_px * 100.0, 1),
        "total_blur_fbo_pixels": int(total_px / (downscale * downscale)),
        "elements": per_el,
    }


def main():
    ap = argparse.ArgumentParser(description="ublur / FrostBlur performance harness")
    ap.add_argument("--seconds", type=float, default=3.0, help="GNOME Shell sampling duration")
    ap.add_argument("--save", type=str, help="Save JSON report to path")
    ap.add_argument("--compare", type=str, help="Compare against saved baseline JSON")
    args = ap.parse_args()

    c_path = C_SRC if C_SRC.exists() else REPO_C_SRC
    shader = audit_shader(c_path)
    ds = shader.get("fb_raw_downscale") or 1.0
    shell = sample_gnome_shell(args.seconds)
    work = compute_pixel_workload(downscale=ds)

    report = {
        "timestamp": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "gnome_shell": shell,
        "shader_audit": shader,
        "workload_estimate": work,
    }

    print(f"=== ublur Performance Harness ({args.seconds:.1f}s) ===")
    if "error" in shell:
        print(f"GNOME Shell: {shell['error']}")
    else:
        print(
            f"GNOME Shell (PID {shell['pid']}, {shell['threads']}t): "
            f"CPU avg={shell['cpu_avg_pct']}% max={shell['cpu_max_pct']}% | "
            f"RSS avg={shell['rss_avg_mb']}MB max={shell['rss_max_mb']}MB"
        )
    print(
        f"Shader: downscale={shader['fb_raw_downscale']}x | "
        f"tex2D_sites={shader['shader_texture2d_sites']} | "
        f"blur_nodes={shader['clutter_blur_node_sites']} | "
        f"presets={shader['total_presets']} ({shader['ublur_enabled_presets']} uBlur / {shader['classic_enabled_presets']} Classic)"
    )
    print(
        f"Fast paths: flat_center={shader['flat_center_fast_path']} | "
        f"zero_blur_bypass={shader['zero_blur_bypass']} | "
        f"ublur_1tap_disp={shader['ublur_1tap_dispersion_fast_path']}"
    )
    print(
        f"Workload (all 14 elements): {work['total_element_pixels']:,} px | "
        f"rim={work['total_rim_pixels']:,} px ({work['rim_share_pct']}%) | "
        f"blur_fbo={work['total_blur_fbo_pixels']:,} px"
    )

    if args.compare:
        base = json.loads(Path(args.compare).read_text())
        bs = base.get("gnome_shell", {})
        if "cpu_avg_pct" in bs and "cpu_avg_pct" in shell:
            print(
                f"Delta vs baseline: CPU {shell['cpu_avg_pct'] - bs['cpu_avg_pct']:+.2f}% | "
                f"RSS {shell['rss_avg_mb'] - bs['rss_avg_mb']:+.1f}MB | "
                f"blur_fbo {work['total_blur_fbo_pixels'] - base['workload_estimate']['total_blur_fbo_pixels']:+,} px"
            )

    if args.save:
        Path(args.save).write_text(json.dumps(report, indent=2))
        print(f"Saved: {args.save}")


if __name__ == "__main__":
    main()
