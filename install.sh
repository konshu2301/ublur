#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EXT_DIR="$HOME/.local/share/gnome-shell/extensions"
THEME_DIR="$HOME/.themes"
CONFIG_DIR="$HOME/.config"

echo "==> Installing GNOME Shell extensions..."
mkdir -p "$EXT_DIR"
rsync -a --exclude='blur/' "$REPO_DIR/extensions/frost@tonikroos/" "$EXT_DIR/frost@tonikroos/"
rsync -a "$REPO_DIR/extensions/dockmagnify@tonikroos/" "$EXT_DIR/dockmagnify@tonikroos/"

echo "==> Building & installing FrostBlur..."
BUILD_DIR="$(mktemp -d)"
meson setup "$BUILD_DIR" "$EXT_DIR/frost@tonikroos/blur-src" \
  --prefix="$EXT_DIR/frost@tonikroos/blur" --libdir=lib
ninja -C "$BUILD_DIR"
ninja -C "$BUILD_DIR" install
rm -rf "$BUILD_DIR"

echo "==> Installing GNOME Shell theme (ublur)..."
mkdir -p "$THEME_DIR/ublur"
rsync -a "$REPO_DIR/themes/ublur/" "$THEME_DIR/ublur/"

echo "==> Installing GTK 4.0 & GTK 3.0 configs..."
mkdir -p "$CONFIG_DIR/gtk-4.0" "$CONFIG_DIR/gtk-3.0"
rsync -a "$REPO_DIR/gtk/gtk-4.0/" "$CONFIG_DIR/gtk-4.0/"
ln -sfn gtk-Light.css "$CONFIG_DIR/gtk-4.0/gtk.css"
ln -sfn gtk-Light.css "$CONFIG_DIR/gtk-4.0/gtk-dark.css"
rsync -a "$REPO_DIR/gtk/gtk-3.0/" "$CONFIG_DIR/gtk-3.0/"

echo "==> Enabling extensions..."
gnome-extensions enable frost@tonikroos || true
gnome-extensions enable dockmagnify@tonikroos || true

echo "Done! Log out and log back in to activate FrostBlur and the theme."
