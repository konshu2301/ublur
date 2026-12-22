# ublur

Liquid Glass theme, GTK styling, and GNOME Shell extensions for Ubuntu / GNOME Shell.

## Structure

- `extensions/frost@tonikroos/` — Liquid Glass `FrostBlur-1.0` C/GLSL shader (`blur-src/`) and GNOME Shell extension
- `extensions/dockmagnify@tonikroos/` — macOS-style dock magnification extension
- `themes/ublur/` — GNOME Shell stylesheet (`~/.themes/ublur`)
- `gtk/gtk-4.0/` — GTK4 / libadwaita theme overrides and assets (`~/.config/gtk-4.0`)
- `gtk/gtk-3.0/` — GTK3 theme overrides (`~/.config/gtk-3.0`)
- `tools/liquid-glass-playground.html` — interactive WebGL shader playground
- `docs/` — design specs and plans
- `install.sh` — builds `FrostBlur` and installs all extensions, themes, and GTK configs

## Install on a new PC

```bash
./install.sh
```

Build dependencies: `meson`, `ninja-build`, `gobject-introspection`, `libglib2.0-dev`, `libmutter-*-dev`.
After running, log out and back in to activate `FrostBlur` and the theme.
