#!/usr/bin/env python3
"""Static invariant check for uBlur liquid-glass shaders (Studio WebGL + FrostBlur C/GLSL)."""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

STUDIO_REQUIRED = [
    "sdDirectPoly",
    "flatGate",
    "BASE_OPTICS",
    "th = (Math.PI / 4) * Math.min(s, 1.0)",
    "buildZip",
    "readZip",
    "u_gCols",
    "u_gPos",
]

C_REQUIRED = [
    "fb_blur_effect",
    "uBlur",
]


def main() -> int:
    errors: list[str] = []

    studio_path = ROOT / "tools" / "liquid-glass-studio.html"
    studio = studio_path.read_text(encoding="utf-8")
    for token in STUDIO_REQUIRED:
        if token not in studio:
            errors.append(f"Studio missing required token: {token!r}")

    c_path = ROOT / "extensions" / "frost@tonikroos" / "blur-src" / "src" / "rounded-blur-effect.c"
    c_src = c_path.read_text(encoding="utf-8")
    for token in C_REQUIRED:
        if token not in c_src:
            errors.append(f"FrostBlur C source missing required token: {token!r}")

    # Guard balanced GLSL braces inside rounded-blur-effect.c
    if c_src.count("{") != c_src.count("}"):
        errors.append("FrostBlur C source has unbalanced braces")

    # Guard no stray legacy brand words in shader sources
    forbidden = "".join(chr(c) for c in (102, 105, 103, 109, 97))
    for p, txt in [(studio_path, studio), (c_path, c_src)]:
        if re.search(forbidden, txt, re.IGNORECASE):
            errors.append(f"Forbidden brand reference found in {p.relative_to(ROOT)}")

    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1

    print("Shader invariant checks OK.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
