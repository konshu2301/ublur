#!/usr/bin/env python3
"""Validate uBlur liquid-glass preset JSON files against expected schema and safe bounds."""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

RANGE_CHECKS = {
    "r": (0, 200),
    "smooth": (0.0, 2.0),
    "frost": (0, 120),
    "depthRatio": (0.0, 1.5),
    "maxDepth": (0, 200),
    "iorCenter": (1.0, 3.0),
    "iorSpread": (0.0, 1.0),
    "lightAngle": (-180, 180),
    "whiteRim": (0.0, 2.0),
    "blackRim": (0.0, 2.0),
    "prismTint": (0.0, 1.0),
    "shadowAlpha": (0.0, 1.0),
}


def validate_values(label: str, values: dict) -> list[str]:
    errors: list[str] = []
    if not isinstance(values, dict):
        return [f"{label}: expected object for values"]
    for key, (lo, hi) in RANGE_CHECKS.items():
        if key not in values:
            continue
        val = values[key]
        if not isinstance(val, (int, float)) or isinstance(val, bool):
            errors.append(f"{label}.{key}: expected numeric value, got {val!r}")
        elif not (lo <= val <= hi):
            errors.append(f"{label}.{key}: value {val} out of range [{lo}, {hi}]")
    return errors


def main() -> int:
    errors: list[str] = []

    all_path = ROOT / "tools" / "ublur-all-sets.json"
    all_data = json.loads(all_path.read_text(encoding="utf-8"))
    if all_data.get("version") != 1 or all_data.get("type") != "ublur-all":
        errors.append("ublur-all-sets.json: invalid version/type header")
    sets = all_data.get("sets", {})
    if not isinstance(sets, dict) or len(sets) < 1:
        errors.append("ublur-all-sets.json: missing or empty 'sets'")
    else:
        for name, cfg in sets.items():
            errors.extend(validate_values(f"ublur-all-sets.{name}", cfg))

    media_path = ROOT / "tools" / "qs_media-preset.json"
    media_data = json.loads(media_path.read_text(encoding="utf-8"))
    if media_data.get("version") != 1 or media_data.get("type") != "ublur-set":
        errors.append("qs_media-preset.json: invalid version/type header")
    errors.extend(validate_values("qs_media-preset.values", media_data.get("values", {})))

    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1

    print(f"Preset validation OK ({len(sets)} sets + qs_media-preset.json).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
