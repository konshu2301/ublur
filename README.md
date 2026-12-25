# ublur

Liquid Glass theme, `FrostBlur-1.0` C/GLSL shader, and interactive WebGL Studio for Ubuntu / GNOME Shell.

## Structure

- `extensions/frost@tonikroos/` — Liquid Glass `FrostBlur-1.0` C/GLSL shader (`blur-src/`) and GNOME Shell extension
- `themes/ublur/` — GNOME Shell stylesheet (`~/.themes/ublur`)
- `tools/` — [uBlur Liquid Glass Studio](tools/README.md), WebGL playground, preset/shader validators, and performance harness
- `docs/` — design specs, [Liquid Glass Math](docs/liquid-glass-math.md), [Studio Shortcuts](docs/studio-shortcuts.md), and [Branching & CI](docs/branching-and-ci.md)
- `.github/workflows/ci.yml` — automated syntax, branding, preset, shader, and Ubuntu build safety checks
- `install.sh` — builds `FrostBlur` and installs extensions, themes, and GTK configs

## Verify Locally

```bash
python3 tools/validate_presets.py
python3 tools/shader_check.py
```

## Install on a new PC

```bash
./install.sh
```

Build dependencies: `meson`, `ninja-build`, `gobject-introspection`, `libglib2.0-dev`, `libmutter-*-dev`.
After running, log out and back in to activate `FrostBlur` and the theme.
