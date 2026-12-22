# Liquid Glass v2 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Upgrade `FrostBlur-1.0` to Approach B (overscanned exterior refraction, adaptive luminance/vibrancy, neutral dual-lobe rim + inner shadow) and verify live on GNOME Shell 50.1.

**Architecture:** Capture an overscanned `raw_bg_fb` (or expand `background_fb` blit? Use a dedicated padded `raw_bg_fb` at `1.0x` so `blur_node`/`brightness_fb` keep exact actor dimensions and zero blur-pipeline side effects!) clamped to the stage framebuffer bounds, pass `u_raw_uv` to `mask_glsl`, and upgrade the optical shading math in `rounded-blur-effect.c`.

**Tech Stack:** C (GObject / Clutter / Cogl), GLSL, Meson/Ninja, GNOME Shell 50.1 GJS (`frost@tonikroos`).

**Spec:** `/home/tonikroos/ublur/docs/superpowers/specs/2026-12-22-liquid-glass-v2-design.md`

## Global Constraints
- Edit live source at `/home/tonikroos/.local/share/gnome-shell/extensions/frost@tonikroos`.
- Rebuild & install `FrostBlur` with Meson/Ninja into `$EXT/blur`.
- Syntax-check `extension.js` via temp `.mjs` copy with `node --check`.
- Do NOT re-add Control Center scrim or hook `quickSettings?.menu` in generic `PopupMenu.open`.
- Do NOT push `/home/tonikroos/ublur`.

## Review Focus
- Actors touching screen edges (dock bottom, Quick Settings top/right): blit rectangle must clamp to `[0, src_w] x [0, src_h]` without out-of-bounds reads or stretched UVs.
- Small actors (`< 48px` height, e.g. power buttons, sliders): `depth` clamp must prevent meniscus folding or inverted text.
- Dark vs bright wallpapers/editors: adaptive luminance must lift dark UI subtly without washing out bright text.
- Resized actors (e.g. dock magnification or notification expansion): `raw_bg_fb` must reallocate cleanly when padded dimensions change.
- Non-background blur mode (`FB_BLUR_MODE_ACTOR`): `u_has_raw` stays `0.0` and `raw_bg_fb` is unused.

---

### Task 1: Add overscanned `raw_bg_fb` capture in `rounded-blur-effect.c`
**Files:**
- Modify: `/home/tonikroos/.local/share/gnome-shell/extensions/frost@tonikroos/blur-src/src/rounded-blur-effect.c`

- [ ] **Step 1:** Add `raw_bg_fb` (`FramebufferData`), `raw_bg_w`, `raw_bg_h`, `raw_uv[4]` (`scale_x, scale_y, off_x, off_y`), and `mask_raw_uv_uniform` to `FbBlurEffect`.
- [ ] **Step 2:** Define `FB_BG_PAD 24`. In `paint_background()`, compute padded source rect clamped to `[0, src_w] x [0, src_h]`, update `raw_bg_fb` if needed, blit `src` into `raw_bg_fb` at `1.0x`, and compute `raw_uv` mapping actor `[0..1]` UV into `raw_bg_fb` `[0..1]` UV. Keep existing `background_fb` blit untouched for `blur_node`.
- [ ] **Step 3:** Bind `raw_bg_fb.texture` (fallback to `background_fb.texture`) to `cogl_sampler1` and upload `u_raw_uv` in `update_mask_uniforms()`. Clear `raw_bg_fb` in `set_actor()` and `finalize()`.
- [ ] **Step 4:** Build & install `FrostBlur` and confirm zero new compiler warnings/errors.

### Task 2: Upgrade `mask_glsl` optics (overscan sampling, adaptive tone, neutral rim + inner shadow)
**Files:**
- Modify: `/home/tonikroos/.local/share/gnome-shell/extensions/frost@tonikroos/blur-src/src/rounded-blur-effect.c`

- [ ] **Step 1:** Remap `cogl_sampler1` lookups using `clamp(uv * u_raw_uv.xy + u_raw_uv.zw + off_raw, 0.001, 0.999)` where `off_raw = off * u_raw_uv.xy` (so real exterior pixels bend inward cleanly at the bezel).
- [ ] **Step 2:** Tighten meniscus (`depth = clamp(min(size.x, size.y) * 0.24, 10.0, 22.0)`, monotonic `slope = pow(t, 2.6) * 1.45`, `thick = 36.0 * u_glass`) and use subtle physical Cauchy dispersion (7-tap normalized weights).
- [ ] **Step 3:** Replace flat dimming on `raw_col` with adaptive luminance lift (`smoothstep` tone curve that lifts darks subtly and gently compresses brights so glass glows naturally over dark editors and stays legible over bright backgrounds).
- [ ] **Step 4:** Replace synthetic rainbow `prism` multiplier on the 1px rim with clean neutral dual-lobe Schlick Fresnel specular + subtle inner bevel shadow (`inner_shadow`) along the inner edge of the meniscus.
- [ ] **Step 5:** Build & install `FrostBlur` cleanly.

### Task 3: Light CSS/brightness calibration & verification
**Files:**
- Modify (if needed): `/home/tonikroos/.local/share/gnome-shell/extensions/frost@tonikroos/extension.js`
- Modify (if needed): `/home/tonikroos/.local/share/gnome-shell/extensions/frost@tonikroos/panel.css`

- [ ] **Step 1:** Raise `DOCK_BRIGHTNESS` / `QS_BRIGHTNESS` / `MENU_BRIGHTNESS` slightly only if needed after live shader test.
- [ ] **Step 2:** Run `FrostBlur` build + `node --check` on temp `.mjs` copy of `extension.js`.
- [ ] **Step 3:** Ask user to log out/in and verify: exterior pixel bending at edges, zero edge smear, neutral crisp rim, natural dark/bright interior tone.
