# Liquid Glass v2 (Approach B) — Short Design

- **Intent:** Bring `FrostBlur` from ~55% to ~90% of Apple macOS Tahoe Liquid Glass optics inside GNOME Shell 50.1 (Wayland) without patching Mutter.
- **Goals:**
  1. Overscanned raw background capture (`FB_BG_PAD = 24` px clamped to stage framebuffer bounds) so curved edges refract **real exterior pixels** instead of clamping/smearing.
  2. Tight, realistic meniscus bevel (`depth` scaled to ~18–22% of min dim, max `22` px) with smooth monotonic exterior-pulling refraction and subtle Cauchy dispersion.
  3. Adaptive luminance/vibrancy inside the glass (lifts dark backgrounds subtly instead of flat `0.78` dimming; tames bright highlights).
  4. Neutral dual-lobe Fresnel specular rim + subtle inner bevel shadow/depth (remove synthetic `prism` rainbow tint on the 1px rim).
- **Non-goals:** Patching Mutter, compositor-wide SDF metaball fusion between separate actors, or pushing `/home/tonikroos/ublur`.
- **Anti-goals:** Re-introducing the Control Center dimming scrim, hooking `quickSettings?.menu` in the generic `PopupMenu.open` hook, or folding/inverting text at pill edges.
- **Constraints:** Live extension lives at `~/.local/share/gnome-shell/extensions/frost@tonikroos`; rebuild & install `FrostBlur` via Meson/Ninja; syntax-check `extension.js` via temp `.mjs`; zero regression on dock/Quick Settings/menus/folders.
- **Approaches:**
  - *A (Shader-only polish):* Low risk, **rejected** — cannot pull exterior pixels past clipped actor box.
  - *B (Overscanned capture + adaptive glass pipeline):* **Picked** — fixes edge smear, dim interior, and fake rim while staying self-contained in `FrostBlur`.
  - *C (Patched Mutter fork):* **Rejected** — breaks on Ubuntu updates.
- **Key calls:**
  - `FB_BG_PAD = 24` px default, stored as per-frame `bg_pad_x0, bg_pad_y0, bg_pad_w, bg_pad_h` (clamped against `cogl_framebuffer_get_width/height(src)`).
  - Pass `u_raw_uv` (`vec4`: scale XY, offset ZW) to `mask_glsl` so `cogl_sampler1` (overscanned unblurred background) maps accurately even when an actor touches a screen edge (dock/top bar).
  - Keep `background_fb` unblurred at `1.0x` for `cogl_sampler1`; keep `brightness_fb` + `blur_node` at actor size for `cogl_sampler0` so existing blur geometry stays identical.
  - Left to builder: exact curve exponents/weights tuned for non-inverted text and crisp 1px rim.
