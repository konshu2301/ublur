# uBlur Tools

- `liquid-glass-studio.html` — uBlur Liquid Glass Studio v1.0 (direct-poly glass, multi-stop gradients, layer map, grouping, smart guides, checkpoints, `.zip` export/import).
- `liquid-glass-playground.html` — interactive WebGL liquid-glass shader playground.
- `studio_server.py` — local server bridge for live preset sync.
- `perf_harness.py` & `perf_baseline.json` — performance audit and baseline metrics for `FrostBlur-1.0`.
- `validate_presets.py` — schema and range validator for `ublur-all-sets.json` and `qs_media-preset.json`.
- `shader_check.py` — static invariant checker for Studio WebGL and `FrostBlur` C/GLSL sources.
- `ublur-all-sets.json` & `qs_media-preset.json` — exported liquid-glass preset definitions.

## Quick Verification

```bash
python3 tools/validate_presets.py
python3 tools/shader_check.py
```
