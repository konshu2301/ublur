# uBlur Liquid Glass Math Reference

Concise reference for the core rendering equations used in `tools/liquid-glass-studio.html` and `extensions/frost@tonikroos/blur-src/src/rounded-blur-effect.c`.

## Default Optics (`BASE_OPTICS`)

- **Light**: `-45°` / `60%`
- **Refraction**: `100`
- **Depth**: `100`
- **Dispersion**: `35`
- **Frost**: `0`
- **Splay**: `0`

## Squircle S-Curve Clamping

Smoothing supports `S` up to `2.0`. The diagonal arc angle is clamped to prevent the `|x| == |y|` branch from inverting:

```js
const th = (Math.PI / 4) * Math.min(s, 1.0);
```

## Shape SDF Strategy

- **4-sided rects (`u_shapeKind < 0.5`)**: original fitted `lp - spine` normal (`refrN = n2`).
- **Non-rect shapes (`ellipse`, `polygon`, `star`, `path`)**: un-folded pixel-space vertex loop `sdDirectPoly(lp, N, outerXY, innerRatio, rC, isStar)` with `outerXY = halfS * 0.98 - rC` and smooth radial normal `refrN = lp / length(lp)`.

## Flat-Center Meniscus (`flatGate`)

To flatten the center surface and curve only the edges without pinching:

```glsl
float flatGate = 1.0 - smoothstep(0.0, mix(0.45, 0.85, fSplay), u);
float rimCurve = pow(1.0 - u, mix(3.5, 1.5, fSplay)) * flatGate;
```

## Multi-Stop Gradients

Both glass and layer-blur fills support up to 6 RGBA stops (`u_gCols[6]`, `u_gPos[6]`, `u_gCount`) with uncapped handle extension and elliptical aspect scaling (`gradAspect`).
