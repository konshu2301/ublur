/* rounded-blur-effect.c
 *
 * Copyright 2025 GNOME Rounded Blur
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "rounded-blur-effect.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const gchar *brightness_glsl_declarations =
"uniform float brightness;                                                 \n";

static const gchar *brightness_glsl =
"  cogl_color_out.rgb *= brightness;                                       \n";

static const gchar *mask_glsl_declarations =
"uniform vec4 u_geom;                                                      \n"
"uniform vec4 u_curve;                                                     \n"
"uniform vec2 u_size;                                                      \n"
"uniform vec4 u_raw_uv;                                                    \n"
"uniform float u_glass;                                                    \n"
"uniform float u_has_raw;                                                  \n"
"uniform float u_bright;                                                   \n"
"uniform vec4 u_opt0;                                                      \n"
"uniform vec4 u_opt1;                                                      \n"
"uniform vec4 u_tint;                                                      \n"
"uniform vec4 u_rim_w;                                                     \n"
"uniform vec4 u_rim_b;                                                     \n"
"uniform vec4 u_ish_u;                                                     \n"
"uniform vec4 u_ish_uc;                                                    \n"
"uniform vec4 u_ish_l;                                                     \n"
"uniform vec4 u_ish_lc;                                                    \n"
"uniform vec4 u_ublur0;                                                    \n"
"uniform vec4 u_ublur1;                                                    \n"
"                                                                          \n"
"float fb_sd_squircle(vec2 pos, vec2 size, vec4 geom, vec4 curve)          \n"
"{                                                                         \n"
"  vec2 q = min(pos, size - pos);                                          \n"
"  float u = min(q.x, q.y);                                                \n"
"  float v = max(q.x, q.y);                                                \n"
"  float r = geom.x;                                                       \n"
"  float p = geom.y;                                                       \n"
"  if (p <= 0.0)                                                           \n"
"    return -u;                                                            \n"
"  if (v >= p)                                                             \n"
"    return -u;                                                            \n"
"  if ((r - v) >= (r - u) * curve.z)                                       \n"
"    return length(vec2(r - v, r - u)) - r;                                \n"
"  float x0 = geom.z;                                                      \n"
"  float y0 = geom.w;                                                      \n"
"  float c1 = curve.x;                                                     \n"
"  float c2 = curve.y;                                                     \n"
"  float t = clamp((p - v) / max(p - x0, 0.0001), 0.0, 1.0);               \n"
"  for (int i = 0; i < 3; i++)                                             \n"
"    {                                                                     \n"
"      float mt = 1.0 - t;                                                 \n"
"      float bx = mt*mt*mt*p + 3.0*mt*mt*t*c1 + 3.0*mt*t*t*c2 + t*t*t*x0;  \n"
"      float by = t*t*t*y0;                                                \n"
"      float dx = 3.0*mt*mt*(c1 - p) + 6.0*mt*t*(c2 - c1) + 3.0*t*t*(x0 - c2); \n"
"      float dy = 3.0*t*t*y0;                                              \n"
"      float ddx = 6.0*mt*(c2 - 2.0*c1 + p) + 6.0*t*(x0 - 2.0*c2 + c1);    \n"
"      float ddy = 6.0*t*y0;                                             \n"
"      float rx = bx - v;                                                  \n"
"      float ry = by - u;                                                  \n"
"      float f = rx * dx + ry * dy;                                        \n"
"      float df = dx * dx + dy * dy + rx * ddx + ry * ddy;                 \n"
"      if (df > 0.00001)                                                   \n"
"        t = clamp(t - f / df, 0.0, 1.0);                                  \n"
"    }                                                                     \n"
"  float mt = 1.0 - t;                                                     \n"
"  float bx = mt*mt*mt*p + 3.0*mt*mt*t*c1 + 3.0*mt*t*t*c2 + t*t*t*x0;      \n"
"  float by = t*t*t*y0;                                                    \n"
"  float dx = 3.0*mt*mt*(c1 - p) + 6.0*mt*t*(c2 - c1) + 3.0*t*t*(x0 - c2);  \n"
"  float dy = 3.0*t*t*y0;                                                  \n"
"  float d = length(vec2(v - bx, u - by));                                 \n"
"  float out_dot = -(v - bx) * dy + (u - by) * dx;                         \n"
"  return (out_dot >= 0.0) ? d : -d;                                       \n"
"}                                                                         \n"
"                                                                          \n"
"float fb_smin2(float a, float b, float k)                                 \n"
"{                                                                         \n"
"  float h = max(k - abs(a - b), 0.0) / max(k, 0.001);                     \n"
"  return min(a, b) - h * h * k * 0.25;                                    \n"
"}                                                                         \n"
"                                                                          \n"
"vec2 fb_grad_no_crease(vec2 pos, vec2 size, float k)                      \n"
"{                                                                         \n"
"  float invK = 0.5 / max(k, 0.001);                                       \n"
"  float ax = pos.x, bx = size.x - pos.x;                                  \n"
"  float ay = pos.y, by = size.y - pos.y;                                  \n"
"  float dx = fb_smin2(ax, bx, k);                                         \n"
"  float dy = fb_smin2(ay, by, k);                                         \n"
"  float wx = clamp(0.5 + (bx - ax) * invK, 0.0, 1.0);                     \n"
"  float wy = clamp(0.5 + (by - ay) * invK, 0.0, 1.0);                     \n"
"  float wxy = clamp(0.5 + (dy - dx) * invK, 0.0, 1.0);                    \n"
"  return vec2(-wxy * (2.0 * wx - 1.0), -(1.0 - wxy) * (2.0 * wy - 1.0));  \n"
"}                                                                         \n"
"                                                                          \n"
"float fb_sd_round_rect(vec2 p, vec2 b, float r)                           \n"
"{                                                                         \n"
"  vec2 q = abs(p) - b + r;                                                \n"
"  return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;               \n"
"}                                                                         \n";

static const gchar *kawase_declarations =
"uniform vec2 u_hp;                                                        \n";

static const gchar *kawase_down_glsl =
"  vec2 kuv = cogl_tex_coord_in[0].st;                                     \n"
"  vec4 ksum = texture2D (cogl_sampler0, kuv) * 4.0;                       \n"
"  ksum += texture2D (cogl_sampler0, kuv - u_hp);                         \n"
"  ksum += texture2D (cogl_sampler0, kuv + u_hp);                         \n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (u_hp.x, -u_hp.y));        \n"
"  ksum += texture2D (cogl_sampler0, kuv - vec2 (u_hp.x, -u_hp.y));        \n"
"  cogl_color_out = ksum * 0.125;                                          \n";

static const gchar *kawase_up_glsl =
"  vec2 kuv = cogl_tex_coord_in[0].st;                                     \n"
"  vec4 ksum = texture2D (cogl_sampler0, kuv + vec2 (-u_hp.x * 2.0, 0.0));\n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (-u_hp.x, u_hp.y)) * 2.0; \n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (0.0, u_hp.y * 2.0));     \n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (u_hp.x, u_hp.y)) * 2.0;  \n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (u_hp.x * 2.0, 0.0));     \n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (u_hp.x, -u_hp.y)) * 2.0; \n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (0.0, -u_hp.y * 2.0));    \n"
"  ksum += texture2D (cogl_sampler0, kuv + vec2 (-u_hp.x, -u_hp.y)) * 2.0;\n"
"  cogl_color_out = ksum * (1.0 / 12.0);                                   \n";

static const gchar *mask_glsl =
"  vec2 uv = cogl_tex_coord_in[0].st;                                      \n"
"  vec2 size = max(u_size, vec2(1.0));                                     \n"
"  vec2 pos = uv * size;                                                   \n"
"  float dist = fb_sd_squircle(pos, size, u_geom, u_curve);                \n"
"  float m = 1.0 - smoothstep(-0.7, 0.7, dist);                            \n"
"  if (u_glass > 0.001 && m > 0.001)                                       \n"
"    {                                                                     \n"
"      /* Liquid Glass v4 + uBlur Glass formula mode (u_ublur0.x > 0.5). */\n"
"      bool isuBlur = (u_ublur0.x > 0.5);                                  \n"
"      float halfMin = min(size.x, size.y) * 0.5;                          \n"
"      float depth = isuBlur                                               \n"
"        ? max(2.0, halfMin * clamp(u_ublur1.x / 100.0, 0.0, 1.0))         \n"
"        : clamp(halfMin * u_opt0.x, 2.0, min(halfMin, u_opt0.y));        \n"
"      bool hasRaw = (u_has_raw > 0.5);                                    \n"
"      bool fullGlass = (u_glass >= 0.999 && hasRaw);                      \n"
"      vec2 ruv = uv * u_raw_uv.xy + u_raw_uv.zw;                          \n"
"      float a = cogl_color_out.a;                                         \n"
"      vec2 halfS = size * 0.5;                                            \n"
"      vec2 lp = pos - halfS;                                              \n"
"      float rEff = min(u_geom.x, halfMin);                                \n"
"      vec3 col;                                                           \n"
"      if (-dist >= depth)                                                 \n"
"        {                                                                 \n"
"          /* Flat center: 1 texture fetch instead of 7 + 4 SDF grads. */  \n"
"          if (fullGlass)                                                  \n"
"            col = texture2D(cogl_sampler1, clamp(ruv, 0.001, 0.999)).rgb * u_bright; \n"
"          else if (hasRaw)                                                \n"
"            {                                                             \n"
"              vec3 bcol = texture2D(cogl_sampler0, clamp(uv, 0.001, 0.999)).rgb; \n"
"              vec3 rcol = texture2D(cogl_sampler1, clamp(ruv, 0.001, 0.999)).rgb * u_bright; \n"
"              col = mix(bcol, rcol, u_glass);                             \n"
"            }                                                             \n"
"          else                                                            \n"
"            col = texture2D(cogl_sampler0, clamp(uv, 0.001, 0.999)).rgb;  \n"
"          col = mix(col, u_tint.rgb * a, u_tint.a * u_glass);             \n"
"        }                                                                 \n"
"      else if (isuBlur)                                                   \n"
"        {                                                                 \n"
"          /* Exact uBlur Glass: inward-folded optical meniscus. */        \n"
"          float u = clamp(-dist / depth, 0.0, 1.0);                       \n"
"          float f_splay = clamp(u_ublur0.w, 0.0, 1.0);                    \n"
"          float f_refr = clamp(u_ublur1.y, 0.0, 1.0);                     \n"
"          float f_disp = clamp(u_ublur1.z, 0.0, 1.0);                     \n"
"          /* Ground-truth fitted uBlur Glass (4.015/255 MAE vs real 160x160). */\n"
"          vec2 spine = clamp(lp, -(halfS - vec2(halfMin)), halfS - vec2(halfMin));\n"
"          vec2 radVec = lp - spine;                                       \n"
"          float radLen = length(radVec);                                  \n"
"          vec2 n2 = (radLen > 0.0001) ? (radVec / radLen) : vec2(0.0, -1.0);\n"
"          float rimCurve = pow(1.0 - u, mix(3.5, 1.5, f_splay));          \n"
"          float dispPx = rimCurve * depth * 1.03 * f_refr * u_glass;      \n"
"          vec2 uvOff = (-n2 * dispPx) / size * u_raw_uv.xy;               \n"
"          if (hasRaw)                                                     \n"
"            {                                                             \n"
"              vec3 raw_col;                                               \n"
"              if (f_disp < 0.001)                                         \n"
"                raw_col = texture2D(cogl_sampler1, clamp(ruv + uvOff, 0.001, 0.999)).rgb * u_bright;\n"
"              else                                                        \n"
"                {                                                         \n"
"                  float kD = -f_disp * 0.1665;                            \n"
"                  vec3 r0 = texture2D(cogl_sampler1, clamp(ruv + uvOff * (1.0 - kD * 1.000), 0.001, 0.999)).rgb;\n"
"                  vec3 r1 = texture2D(cogl_sampler1, clamp(ruv + uvOff * (1.0 - kD * 0.667), 0.001, 0.999)).rgb;\n"
"                  vec3 r2 = texture2D(cogl_sampler1, clamp(ruv + uvOff * (1.0 - kD * 0.333), 0.001, 0.999)).rgb;\n"
"                  vec3 r3 = texture2D(cogl_sampler1, clamp(ruv + uvOff, 0.001, 0.999)).rgb;\n"
"                  vec3 r4 = texture2D(cogl_sampler1, clamp(ruv + uvOff * (1.0 + kD * 0.333), 0.001, 0.999)).rgb;\n"
"                  vec3 r5 = texture2D(cogl_sampler1, clamp(ruv + uvOff * (1.0 + kD * 0.667), 0.001, 0.999)).rgb;\n"
"                  vec3 r6 = texture2D(cogl_sampler1, clamp(ruv + uvOff * (1.0 + kD * 1.000), 0.001, 0.999)).rgb;\n"
"                  raw_col = (r0 * vec3(0.42, 0.04, 0.00)                  \n"
"                           + r1 * vec3(0.34, 0.16, 0.00)                  \n"
"                           + r2 * vec3(0.20, 0.28, 0.00)                  \n"
"                           + r3 * vec3(0.00, 0.36, 0.10)                  \n"
"                           + r4 * vec3(0.00, 0.16, 0.30)                  \n"
"                           + r5 * vec3(0.00, 0.00, 0.38)                  \n"
"                           + r6 * vec3(0.04, 0.00, 0.22)) * u_bright;     \n"
"                }                                                         \n"
"              col = fullGlass ? raw_col : mix(texture2D(cogl_sampler0, clamp(uv, 0.001, 0.999)).rgb, raw_col, u_glass);\n"
"            }                                                             \n"
"          else                                                            \n"
"            col = texture2D(cogl_sampler0, clamp(uv, 0.001, 0.999)).rgb;  \n"
"          col = mix(col, u_tint.rgb * a, u_tint.a * u_glass);             \n"
"          float laRad = (u_ublur0.y - 90.0) * 0.0174532925;               \n"
"          vec2 lDir = vec2(cos(laRad), sin(laRad));                       \n"
"          float dL = dot(n2, lDir);                                     \n"
"          float key = pow(max(0.0, dL), mix(3.2, 1.3, f_splay));          \n"
"          float opp = pow(max(0.0, -dL), mix(3.2, 1.3, f_splay)) * 0.90;  \n"
"          float rimLine = 1.0 - smoothstep(0.0, 2.0, -dist);              \n"
"          float fSpec = (rimLine * (0.06 + 0.55 * (key + opp)) + f_splay * rimCurve * 0.14 * (key + opp)) * u_ublur0.z * u_glass;\n"
"          col += vec3(fSpec * a);                                         \n"
"        }                                                                 \n"
"      else                                                                \n"
"        {                                                                 \n"
"          float u = clamp(-dist / depth, 0.0, 1.0);                       \n"
"          float k = max(depth * 1.50, 4.0);                               \n"
"          vec2 grad = fb_grad_no_crease(pos, size, k);                      \n"
"          float glen = length(grad);                                      \n"
"          vec2 n2 = (glen > 0.0001) ? (grad / glen) : vec2(0.0, -1.0);    \n"
"          float rInv = pow(1.0 - u, u_opt0.z);                            \n"
"          float f_slope = u_opt0.w;                                       \n"
"          float f_thick = u_opt1.x;                                       \n"
"          float f_iorC = u_opt1.y;                                        \n"
"          float f_iorD = u_opt1.z;                                        \n"
"          float nz = sqrt(max(1.0 - min(rInv * rInv, 0.94) * 0.88, 0.08));\n"
"          vec3 N = normalize(vec3(n2 * rInv * f_slope, nz));              \n"
"          vec3 I = vec3(0.0, 0.0, -1.0);                                  \n"
"          vec2 scale = (f_thick * u_glass) / size * u_raw_uv.xy;          \n"
"          if (hasRaw)                                                     \n"
"            {                                                             \n"
"              vec3 raw_col;                                               \n"
"              if (f_thick < 0.001)                                        \n"
"                {                                                         \n"
"                  /* thick == 0 (e.g. dock): 1 tap instead of 7. */       \n"
"                  raw_col = texture2D(cogl_sampler1, clamp(ruv, 0.001, 0.999)).rgb * u_bright; \n"
"                }                                                         \n"
"              else if (f_iorD < 0.0001)                                   \n"
"                {                                                         \n"
"                  /* iorSpread == 0 (e.g. window): 1 refract tap instead of 7. */ \n"
"                  vec2 off = refract(I, N, 1.0 / f_iorC).xy * scale;      \n"
"                  raw_col = texture2D(cogl_sampler1, clamp(ruv + off, 0.001, 0.999)).rgb * u_bright; \n"
"                }                                                         \n"
"              else                                                        \n"
"                {                                                         \n"
"                  float iorC = f_iorC;                                    \n"
"                  float iorD = f_iorD;                                    \n"
"                  vec2 off0 = refract(I, N, 1.0 / (iorC - 3.0 * iorD)).xy * scale; \n"
"                  vec2 off1 = refract(I, N, 1.0 / (iorC - 2.0 * iorD)).xy * scale; \n"
"                  vec2 off2 = refract(I, N, 1.0 / (iorC - 1.0 * iorD)).xy * scale; \n"
"                  vec2 off3 = refract(I, N, 1.0 / iorC).xy * scale;       \n"
"                  vec2 off4 = refract(I, N, 1.0 / (iorC + 1.0 * iorD)).xy * scale; \n"
"                  vec2 off5 = refract(I, N, 1.0 / (iorC + 2.0 * iorD)).xy * scale; \n"
"                  vec2 off6 = refract(I, N, 1.0 / (iorC + 3.0 * iorD)).xy * scale; \n"
"                  vec3 r0 = texture2D(cogl_sampler1, clamp(ruv + off0, 0.001, 0.999)).rgb; \n"
"                  vec3 r1 = texture2D(cogl_sampler1, clamp(ruv + off1, 0.001, 0.999)).rgb; \n"
"                  vec3 r2 = texture2D(cogl_sampler1, clamp(ruv + off2, 0.001, 0.999)).rgb; \n"
"                  vec3 r3 = texture2D(cogl_sampler1, clamp(ruv + off3, 0.001, 0.999)).rgb; \n"
"                  vec3 r4 = texture2D(cogl_sampler1, clamp(ruv + off4, 0.001, 0.999)).rgb; \n"
"                  vec3 r5 = texture2D(cogl_sampler1, clamp(ruv + off5, 0.001, 0.999)).rgb; \n"
"                  vec3 r6 = texture2D(cogl_sampler1, clamp(ruv + off6, 0.001, 0.999)).rgb; \n"
"                  raw_col = (r0 * vec3(0.42, 0.04, 0.00)                  \n"
"                           + r1 * vec3(0.34, 0.16, 0.00)                  \n"
"                           + r2 * vec3(0.20, 0.28, 0.00)                  \n"
"                           + r3 * vec3(0.00, 0.36, 0.10)                  \n"
"                           + r4 * vec3(0.00, 0.16, 0.30)                  \n"
"                           + r5 * vec3(0.00, 0.00, 0.38)                  \n"
"                           + r6 * vec3(0.04, 0.00, 0.22)) * u_bright;     \n"
"                }                                                         \n"
"              if (fullGlass)                                              \n"
"                col = raw_col;                                            \n"
"              else                                                        \n"
"                col = mix(texture2D(cogl_sampler0, clamp(uv, 0.001, 0.999)).rgb, raw_col, u_glass); \n"
"            }                                                             \n"
"          else                                                            \n"
"            col = texture2D(cogl_sampler0, clamp(uv, 0.001, 0.999)).rgb;  \n"
"          col = mix(col, u_tint.rgb * a, u_tint.a * u_glass);             \n"
"          /* Apple Liquid Glass directional diagonal Fresnel rim + bevel. */ \n"
"          vec2 lDir = vec2(-0.7986, -0.6018);                             \n"
"          vec2 nDir = normalize(n2 + vec2(1e-5));                         \n"
"          float rimAng = abs(dot(nDir, lDir));                            \n"
"          float wRim = (1.0 - smoothstep(0.0, max(u_rim_w.y, 0.2), abs(dist + u_rim_w.y * 0.5))) * u_rim_w.x * u_glass; \n"
"          float wT = clamp(1.0 - (1.0 - rimAng) / max(u_rim_w.z, 0.001), 0.0, 1.0); \n"
"          float wArc = wT * wT * (3.0 - 2.0 * wT);                        \n"
"          float wBias = mix(0.10, 1.0, wArc) * (0.82 + 0.18 * max(0.0, dot(nDir, lDir))); \n"
"          float bevel = (1.0 - smoothstep(0.0, max(u_rim_w.y * 3.5, 2.5), -dist)) * (0.28 * wArc * u_rim_w.x * u_glass); \n"
"          vec3 neutral_spec = vec3(1.0 + u_rim_w.w * n2.x, 1.0, 1.0 - u_rim_w.w * n2.x); \n"
"          col += neutral_spec * ((wRim * wBias + bevel) * a);             \n"
"        }                                                                 \n"
"      /* uBlur-exact inner shadows across full card (zero seam cut). */   \n"
"      if (u_ish_uc.y > 0.001)                                             \n"
"        {                                                                 \n"
"          float sdU = fb_sd_round_rect(lp - u_ish_u.xy, halfS - vec2(u_ish_u.w), max(0.0, rEff - u_ish_u.w)); \n"
"          float mU = smoothstep(-u_ish_u.z, u_ish_u.z, sdU) * u_ish_uc.y * u_glass; \n"
"          col = mix(col, vec3(u_ish_uc.x) * a, mU);                       \n"
"        }                                                                 \n"
"      if (u_ish_lc.y > 0.001)                                             \n"
"        {                                                                 \n"
"          float sdL = fb_sd_round_rect(lp - u_ish_l.xy, halfS - vec2(u_ish_l.w), max(0.0, rEff - u_ish_l.w)); \n"
"          float mL = smoothstep(-u_ish_l.z, u_ish_l.z, sdL) * u_ish_lc.y * u_glass; \n"
"          col = mix(col, vec3(u_ish_lc.x) * a, mL);                       \n"
"        }                                                                 \n"
"      /* Black outer perimeter hairline rim. */                           \n"
"      if (u_rim_b.x > 0.001)                                              \n"
"        {                                                                 \n"
"          float bDist = abs(dist - u_rim_b.y * 0.25);                     \n"
"          float bCore = 1.0 - smoothstep(0.0, u_rim_b.y, bDist);          \n"
"          float bEdge = 1.0 - smoothstep(0.0, u_rim_b.y + u_rim_b.z, bDist); \n"
"          float bRim = mix(bCore, bEdge, 0.55) * u_rim_b.x * u_glass;     \n"
"          col *= (1.0 - clamp(bRim, 0.0, 1.0));                           \n"
"        }                                                                 \n"
"      cogl_color_out.rgb = clamp(col, 0.0, a) * m;                        \n"
"      cogl_color_out.a   = a * m;                                         \n"
"    }                                                                     \n"
"  else                                                                    \n"
"    {                                                                     \n"
"      cogl_color_out.rgb *= m;                                            \n"
"      cogl_color_out.a   *= m;                                            \n"
"    }                                                                     \n";

#define MIN_DOWNSCALE_SIZE 256.f
#define MAX_RADIUS 12.f
#define FB_BG_PAD 24.f
#define FB_FROST_RADIUS 4.00f
#define FB_RAW_DOWNSCALE 1.f

typedef struct
{
  float frost;
  float opt0[4];   /* depthRatio, maxDepth, slopePow, slopeGain */
  float opt1[4];   /* thick, iorCenter, iorSpread/6, frost */
  float tint[4];   /* r, g, b, alpha */
  float rim_w[4];  /* strength, width, spread, prismTint */
  float rim_b[4];  /* strength, width, spread, 0 */
  float ish_u[4];  /* x, y, blur*0.5, spread */
  float ish_uc[4]; /* col (0=black, 1=white), alpha, 0, 0 */
  float ish_l[4];  /* x, y, blur*0.5, spread */
  float ish_lc[4]; /* col (0=black, 1=white), alpha, 0, 0 */
  float ublur0[4]; /* enabled (0/1), lightAngleDeg, lightIntensity01, splay01 */
  float ublur1[4]; /* depthPx, refraction01, dispersion01, frostPx */
} FbGlassPreset;

/* Generated from ublur-all-sets.json */
static const FbGlassPreset k_glass_presets[] = {
  /*  0: qs_media */
  { 4.00f, { 0.420f, 42.00f, 4.100f, 1.020f }, { 140.00f, 1.6300f, 0.05000f, 4.00f }, { 1.0000f, 1.0000f, 1.0000f, 0.040f }, { 0.460f, 1.000f, 0.730f, 0.120f }, { 0.160f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.210f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.220f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 4.0f } },
  /*  1: qs_slider */
  { 4.00f, { 0.420f, 42.00f, 4.100f, 1.020f }, { 140.00f, 1.6300f, 0.05000f, 4.00f }, { 1.0000f, 1.0000f, 1.0000f, 0.040f }, { 0.460f, 1.000f, 0.730f, 0.120f }, { 0.160f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.210f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.220f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 4.0f } },
  /*  2: qs_toggle */
  { 4.00f, { 1.000f, 42.00f, 4.100f, 1.040f }, { 140.00f, 1.6300f, 0.05000f, 4.00f }, { 1.0000f, 1.0000f, 1.0000f, 0.040f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 4.0f } },
  /*  3: qs_sys */
  { 4.00f, { 0.720f, 42.00f, 1.800f, 0.380f }, { 182.00f, 1.5300f, 0.05000f, 4.00f }, { 1.0000f, 1.0000f, 1.0000f, 0.000f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.000f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.000f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 4.0f } },
  /*  4: qs_card */
  { 4.00f, { 1.000f, 42.00f, 4.100f, 1.040f }, { 140.00f, 1.6300f, 0.05000f, 4.00f }, { 1.0000f, 1.0000f, 1.0000f, 0.040f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 4.0f } },
  /*  5: dock */
  { 24.00f, { 0.920f, 138.00f, 2.200f, 0.740f }, { 0.00f, 1.8000f, 0.04300f, 24.00f }, { 0.3490f, 0.3490f, 0.3490f, 0.280f }, { 0.140f, 1.450f, 1.000f, 0.120f }, { 0.140f, 0.850f, 0.700f, 0.0f }, { 0.00f, 40.00f, 17.50f, -35.00f }, { 0.0f, 0.180f, 0.0f, 0.0f }, { 0.00f, -40.00f, 7.50f, -36.00f }, { 1.0f, 0.030f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 24.0f } },
  /*  6: window */
  { 19.00f, { 1.000f, 65.00f, 5.000f, 2.000f }, { 140.00f, 1.4300f, 0.00000f, 19.00f }, { 0.1333f, 0.1333f, 0.1490f, 0.510f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 19.0f } },
  /*  7: menu */
  { 13.50f, { 1.000f, 42.00f, 4.100f, 1.040f }, { 140.00f, 1.6300f, 0.05000f, 13.50f }, { 0.0000f, 0.0000f, 0.0000f, 0.260f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 13.5f } },
  /*  8: modal */
  { 10.00f, { 0.420f, 42.00f, 2.800f, 0.900f }, { 140.00f, 1.4000f, 0.01817f, 10.00f }, { 1.0000f, 1.0000f, 1.0000f, 0.000f }, { 0.720f, 1.150f, 0.650f, 0.120f }, { 0.280f, 0.850f, 0.700f, 0.0f }, { 0.00f, 40.00f, 15.00f, -40.00f }, { 1.0f, 0.350f, 0.0f, 0.0f }, { 0.00f, -40.00f, 10.00f, -40.00f }, { 1.0f, 0.250f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 10.0f } },
  /*  9: folder */
  { 13.50f, { 1.000f, 42.00f, 4.100f, 1.040f }, { 140.00f, 1.6300f, 0.05000f, 13.50f }, { 0.0000f, 0.0000f, 0.0000f, 0.180f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 13.5f } },
  /* 10: switcher */
  { 13.50f, { 1.000f, 42.00f, 4.100f, 1.040f }, { 140.00f, 1.6300f, 0.05000f, 13.50f }, { 0.0196f, 0.0196f, 0.0196f, 0.150f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 13.5f } },
  /* 11: notif */
  { 9.00f, { 1.000f, 42.00f, 4.100f, 1.040f }, { 140.00f, 1.6300f, 0.05000f, 9.00f }, { 0.0000f, 0.0000f, 0.0000f, 0.260f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 9.0f } },
  /* 12: osd */
  { 4.50f, { 0.360f, 55.00f, 3.850f, 0.800f }, { 240.00f, 1.3200f, 0.01817f, 4.50f }, { 0.0000f, 0.0000f, 0.0000f, 0.520f }, { 0.000f, 1.150f, 0.650f, 0.120f }, { 0.000f, 0.850f, 0.700f, 0.0f }, { 0.00f, 40.00f, 15.00f, -40.00f }, { 1.0f, 0.000f, 0.0f, 0.0f }, { 0.00f, -40.00f, 10.00f, -40.00f }, { 1.0f, 0.000f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 4.5f } },
  /* 13: cal_events */
  { 9.00f, { 1.000f, 42.00f, 4.100f, 1.040f }, { 140.00f, 1.6300f, 0.05000f, 9.00f }, { 0.0000f, 0.0000f, 0.0000f, 0.260f }, { 0.330f, 1.000f, 0.600f, 0.120f }, { 0.140f, 1.150f, 1.100f, 0.0f }, { -7.00f, 42.00f, 35.00f, -41.00f }, { 0.0f, 0.260f, 0.0f, 0.0f }, { 2.00f, -40.00f, 21.00f, -43.00f }, { 1.0f, 0.210f, 0.0f, 0.0f }, { 0.0f, -45.0f, 0.60f, 0.0f }, { 48.0f, 1.0f, 1.0f, 9.0f } },
};
#define FB_NUM_GLASS_PRESETS ((int) G_N_ELEMENTS (k_glass_presets))

typedef enum
{
  ACTOR_PAINTED = 1 << 0,
  BLUR_APPLIED = 1 << 1,
} CacheFlags;

typedef struct
{
  CoglFramebuffer *framebuffer;
  CoglPipeline *pipeline;
  CoglTexture *texture;
} FramebufferData;

struct _FbBlurEffect
{
  ClutterEffect parent_instance;

  ClutterActor *actor;

  unsigned int tex_width;
  unsigned int tex_height;

  /* The cached contents */
  FramebufferData actor_fb;
  CacheFlags cache_flags;

  FramebufferData background_fb;
  FramebufferData raw_bg_fb;
  unsigned int raw_bg_w;
  unsigned int raw_bg_h;
  /* Dual-Kawase blur pyramid FBOs (half / quarter / upsampled half) */
  FramebufferData kw_half_fb;
  FramebufferData kw_quarter_fb;
  FramebufferData kw_out_fb;
  CoglPipeline *kw_down1_pipe;
  CoglPipeline *kw_down2_pipe;
  CoglPipeline *kw_up_pipe;
  int kw_down1_hp_uniform;
  int kw_down2_hp_uniform;
  int kw_up_hp_uniform;
  unsigned int kw_half_w;
  unsigned int kw_half_h;
  unsigned int kw_q_w;
  unsigned int kw_q_h;
  CoglTexture *kw_tex;
  float raw_px0;
  float raw_py0;
  float raw_span_w;
  float raw_span_h;
  float raw_uv[4];
  FramebufferData brightness_fb;
  int brightness_uniform;

  FramebufferData mask_fb;
  int mask_geom_uniform;
  int mask_curve_uniform;
  int mask_size_uniform;
  int mask_raw_uv_uniform;
  int mask_glass_uniform;
  int mask_has_raw_uniform;
  int mask_bright_uniform;
  int mask_opt0_uniform;
  int mask_opt1_uniform;
  int mask_tint_uniform;
  int mask_rim_w_uniform;
  int mask_rim_b_uniform;
  int mask_ish_u_uniform;
  int mask_ish_uc_uniform;
  int mask_ish_l_uniform;
  int mask_ish_lc_uniform;
  int mask_ublur0_uniform;
  int mask_ublur1_uniform;

  FbBlurMode mode;
  float downscale_factor;
  float brightness;
  int radius;

  float corner_radius;
  float corner_smoothing;
  float liquid_glass;
  int glass_preset;

  /* Lossless per-frame uniform & texture-bind cache */
  gboolean mask_cache_valid;
  float cache_w;
  float cache_h;
  float cache_r;
  float cache_s;
  float cache_glass;
  float cache_bright;
  int cache_preset;
  float cache_raw_uv[4];
  CoglTexture *cache_raw_tex;
  CoglTexture *cache_layer0_tex;

  /* Not owned: borrowed from the backend of the actor's ClutterContext. */
  CoglContext *cogl_context;
};

G_DEFINE_TYPE (FbBlurEffect, fb_blur_effect, CLUTTER_TYPE_EFFECT)

enum {
  PROP_0,
  PROP_RADIUS,
  PROP_BRIGHTNESS,
  PROP_MODE,
  PROP_CORNER_RADIUS,
  PROP_CORNER_SMOOTHING,
  PROP_LIQUID_GLASS,
  PROP_GLASS_PRESET,
  N_PROPS
};

static GParamSpec *properties [N_PROPS] = { NULL, };

/* clutter_get_default_backend() was dropped in mutter/clutter 51, so fetch the
 * backend through the ClutterContext owned by the actor instead. The
 * paint-context framebuffer is used as a fallback. */
static CoglContext *
get_cogl_context (FbBlurEffect        *self,
                  ClutterPaintContext *paint_context)
{
  ClutterContext *clutter_context;
  ClutterBackend *backend;
  CoglContext *ctx = NULL;

  if (self->actor)
    {
      clutter_context = clutter_actor_get_context (self->actor);
      if (clutter_context)
        {
          backend = clutter_context_get_backend (clutter_context);
          if (backend)
            ctx = clutter_backend_get_cogl_context (backend);
        }
    }

  if (!ctx && paint_context)
    {
      CoglFramebuffer *framebuffer =
        clutter_paint_context_get_framebuffer (paint_context);

      if (framebuffer)
        ctx = cogl_framebuffer_get_context (framebuffer);
    }

  return ctx;
}

static CoglPipeline*
create_base_pipeline (CoglContext *ctx)
{
  static CoglPipeline *base_pipeline = NULL;

  if (G_UNLIKELY (base_pipeline == NULL))
    {
      g_return_val_if_fail (ctx != NULL, NULL);

      base_pipeline = cogl_pipeline_new (ctx);
      cogl_pipeline_set_layer_null_texture (base_pipeline, 0);
      cogl_pipeline_set_layer_filters (base_pipeline,
                                       0,
                                       COGL_PIPELINE_FILTER_LINEAR,
                                       COGL_PIPELINE_FILTER_LINEAR);
      cogl_pipeline_set_layer_wrap_mode (base_pipeline,
                                         0,
                                         COGL_PIPELINE_WRAP_MODE_CLAMP_TO_EDGE);
    }

  return cogl_pipeline_copy (base_pipeline);
}

static CoglPipeline*
create_brightness_pipeline (CoglContext *ctx)
{
  static CoglPipeline *brightness_pipeline = NULL;

  if (G_UNLIKELY (brightness_pipeline == NULL))
    {
      CoglSnippet *snippet;

      brightness_pipeline = create_base_pipeline (ctx);

      snippet = cogl_snippet_new (COGL_SNIPPET_HOOK_FRAGMENT,
                                  brightness_glsl_declarations,
                                  brightness_glsl);
      cogl_pipeline_add_snippet (brightness_pipeline, snippet);
      g_object_unref (snippet);
    }

  return cogl_pipeline_copy (brightness_pipeline);
}

static CoglPipeline*
create_kawase_pipeline (CoglContext *ctx, gboolean upsample)
{
  CoglPipeline *pipe = create_base_pipeline (ctx);
  CoglSnippet *snippet = cogl_snippet_new (COGL_SNIPPET_HOOK_FRAGMENT,
                                           kawase_declarations,
                                           upsample ? kawase_up_glsl : kawase_down_glsl);
  cogl_pipeline_add_snippet (pipe, snippet);
  g_object_unref (snippet);
  return pipe;
}

static CoglPipeline*
create_mask_pipeline (CoglContext *ctx)
{
  static CoglPipeline *mask_pipeline = NULL;

  if (G_UNLIKELY (mask_pipeline == NULL))
  {
    CoglSnippet *snippet;
    mask_pipeline = create_base_pipeline (ctx);
    cogl_pipeline_set_layer_combine (mask_pipeline, 1, "RGBA = REPLACE(PREVIOUS)", NULL);
    cogl_pipeline_set_layer_wrap_mode (mask_pipeline, 1, COGL_PIPELINE_WRAP_MODE_CLAMP_TO_EDGE);
    cogl_pipeline_set_layer_filters (mask_pipeline, 1,
                                     COGL_PIPELINE_FILTER_LINEAR,
                                     COGL_PIPELINE_FILTER_LINEAR);
    snippet = cogl_snippet_new (COGL_SNIPPET_HOOK_FRAGMENT,
                                mask_glsl_declarations,
                                mask_glsl);
    cogl_pipeline_add_snippet (mask_pipeline, snippet);
    g_object_unref (snippet);
  }

  return cogl_pipeline_copy (mask_pipeline);
}

static void
update_brightness (FbBlurEffect *self,
                   uint8_t        paint_opacity)
{
  CoglColor color;

  if (!self->brightness_fb.pipeline)
    return;

  cogl_color_init_from_4f (&color,
                           paint_opacity / 255.0, paint_opacity / 255.0,
                           paint_opacity / 255.0, paint_opacity / 255.0);
  cogl_pipeline_set_color (self->brightness_fb.pipeline, &color);

  if (self->brightness_uniform > -1)
    {
      cogl_pipeline_set_uniform_1f (self->brightness_fb.pipeline,
                                    self->brightness_uniform,
                                    self->brightness);
    }
}

static void
update_mask_uniforms (FbBlurEffect *self,
                      float          width,
                      float          height)
{
  if (!self->mask_fb.pipeline)
    return;

  CoglTexture *raw_tex = NULL;
  float has_raw = 0.f;
  if (self->mode == FB_BLUR_MODE_BACKGROUND &&
      (self->kw_tex || self->raw_bg_fb.texture || self->background_fb.texture))
    {
      raw_tex = self->kw_tex
                  ? self->kw_tex
                  : (self->raw_bg_fb.texture
                       ? self->raw_bg_fb.texture
                       : self->background_fb.texture);
      has_raw = 1.f;
    }
  const float fallback_uv[4] = { 1.f, 1.f, 0.f, 0.f };
  const float *ruv = self->raw_bg_fb.texture ? self->raw_uv : fallback_uv;
  int preset_idx = CLAMP (self->glass_preset, 0, FB_NUM_GLASS_PRESETS - 1);

  gboolean geom_same = self->mask_cache_valid &&
                       self->cache_w == width &&
                       self->cache_h == height &&
                       self->cache_r == self->corner_radius &&
                       self->cache_s == self->corner_smoothing;

  if (!geom_same)
    {
      float max_r = MAX (0.f, MIN (width, height) * 0.5f);
      float r = CLAMP (self->corner_radius, 0.f, max_r);
      float s = CLAMP (self->corner_smoothing, 0.f, 1.f);
      if ((1.f + s) * r > max_r && r > 1e-4f)
        s = MAX (0.f, max_r / r - 1.f);

      float p = (1.f + s) * r;
      float theta = ((float) M_PI / 4.f) * s;
      float x0 = r * (1.f - sinf (theta));
      float y0 = r * (1.f - cosf (theta));
      float tan_t = tanf (theta);
      float x_tan = (theta > 1e-5f) ? (x0 + y0 / tan_t) : r;
      float c1 = p - (2.f / 3.f) * (p - x_tan);
      float c2 = x_tan;

      if (self->mask_geom_uniform > -1)
        {
          const float geom[4] = { r, p, x0, y0 };
          cogl_pipeline_set_uniform_float (self->mask_fb.pipeline,
                                           self->mask_geom_uniform,
                                           4, 1, geom);
        }
      if (self->mask_curve_uniform > -1)
        {
          const float curve[4] = { c1, c2, tan_t, 0.f };
          cogl_pipeline_set_uniform_float (self->mask_fb.pipeline,
                                           self->mask_curve_uniform,
                                           4, 1, curve);
        }
      if (self->mask_size_uniform > -1)
        {
          const float size[2] = { width, height };
          cogl_pipeline_set_uniform_float (self->mask_fb.pipeline,
                                           self->mask_size_uniform,
                                           2, 1, size);
        }
      self->cache_w = width;
      self->cache_h = height;
      self->cache_r = self->corner_radius;
      self->cache_s = self->corner_smoothing;
    }

  if (!self->mask_cache_valid || self->cache_glass != self->liquid_glass)
    {
      if (self->mask_glass_uniform > -1)
        cogl_pipeline_set_uniform_1f (self->mask_fb.pipeline,
                                      self->mask_glass_uniform,
                                      self->liquid_glass);
      self->cache_glass = self->liquid_glass;
    }

  if (!self->mask_cache_valid || self->cache_raw_tex != raw_tex)
    {
      if (raw_tex)
        cogl_pipeline_set_layer_texture (self->mask_fb.pipeline, 1, raw_tex);
      if (self->mask_has_raw_uniform > -1)
        cogl_pipeline_set_uniform_1f (self->mask_fb.pipeline,
                                      self->mask_has_raw_uniform,
                                      has_raw);
      self->cache_raw_tex = raw_tex;
    }

  if (!self->mask_cache_valid ||
      self->cache_raw_uv[0] != ruv[0] ||
      self->cache_raw_uv[1] != ruv[1] ||
      self->cache_raw_uv[2] != ruv[2] ||
      self->cache_raw_uv[3] != ruv[3])
    {
      if (self->mask_raw_uv_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline,
                                         self->mask_raw_uv_uniform,
                                         4, 1, ruv);
      self->cache_raw_uv[0] = ruv[0];
      self->cache_raw_uv[1] = ruv[1];
      self->cache_raw_uv[2] = ruv[2];
      self->cache_raw_uv[3] = ruv[3];
    }

  if (!self->mask_cache_valid || self->cache_bright != self->brightness)
    {
      if (self->mask_bright_uniform > -1)
        cogl_pipeline_set_uniform_1f (self->mask_fb.pipeline,
                                      self->mask_bright_uniform,
                                      self->brightness);
      self->cache_bright = self->brightness;
    }

  if (!self->mask_cache_valid || self->cache_preset != preset_idx)
    {
      const FbGlassPreset *p = &k_glass_presets[preset_idx];
      if (self->mask_opt0_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_opt0_uniform, 4, 1, p->opt0);
      if (self->mask_opt1_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_opt1_uniform, 4, 1, p->opt1);
      if (self->mask_tint_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_tint_uniform, 4, 1, p->tint);
      if (self->mask_rim_w_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_rim_w_uniform, 4, 1, p->rim_w);
      if (self->mask_rim_b_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_rim_b_uniform, 4, 1, p->rim_b);
      if (self->mask_ish_u_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_ish_u_uniform, 4, 1, p->ish_u);
      if (self->mask_ish_uc_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_ish_uc_uniform, 4, 1, p->ish_uc);
      if (self->mask_ish_l_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_ish_l_uniform, 4, 1, p->ish_l);
      if (self->mask_ish_lc_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_ish_lc_uniform, 4, 1, p->ish_lc);
      if (self->mask_ublur0_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_ublur0_uniform, 4, 1, p->ublur0);
      if (self->mask_ublur1_uniform > -1)
        cogl_pipeline_set_uniform_float (self->mask_fb.pipeline, self->mask_ublur1_uniform, 4, 1, p->ublur1);
      self->cache_preset = preset_idx;
    }

  self->mask_cache_valid = TRUE;
}

static void
setup_projection_matrix (CoglFramebuffer *framebuffer,
                         float            width,
                         float            height)
{
  graphene_matrix_t projection;

  graphene_matrix_init_translate (&projection,
                                  &GRAPHENE_POINT3D_INIT (-width / 2.0,
                                                          -height / 2.0,
                                                          0.f));
  graphene_matrix_scale (&projection, 2.0 / width, -2.0 / height, 1.f);

  cogl_framebuffer_set_projection_matrix (framebuffer, &projection);
}

static gboolean
update_fbo (CoglContext     *ctx,
            FramebufferData *data,
            unsigned int     width,
            unsigned int     height,
            float            downscale_factor)
{
  if (!ctx)
    return FALSE;



  g_clear_object (&data->texture);
  g_clear_object (&data->framebuffer);

  float new_width = floorf (width / downscale_factor);
  float new_height = floorf (height / downscale_factor);
  if (new_width < 1.f || new_height < 1.f)
    return FALSE;

  data->texture = cogl_texture_2d_new_with_size (ctx, new_width, new_height);
  if (!data->texture)
    return FALSE;

  cogl_pipeline_set_layer_texture (data->pipeline, 0, data->texture);

  data->framebuffer =
    COGL_FRAMEBUFFER (cogl_offscreen_new_with_texture (data->texture));
  if (!data->framebuffer)
    {
      g_warning ("%s: Unable to create an Offscreen buffer", G_STRLOC);
      return FALSE;
    }

  setup_projection_matrix (data->framebuffer, new_width, new_height);

  return TRUE;
}

static gboolean
update_actor_fbo (FbBlurEffect *self,
                  unsigned int   width,
                  unsigned int   height,
                  float          downscale_factor)
{
  if (self->tex_width == width &&
      self->tex_height == height &&
      self->downscale_factor == downscale_factor &&
      self->actor_fb.framebuffer)
    {
      return TRUE;
    }

  self->cache_flags &= ~ACTOR_PAINTED;

  return update_fbo (self->cogl_context,
                     &self->actor_fb, width, height, downscale_factor);
}

static gboolean
update_brightness_fbo (FbBlurEffect *self,
                       unsigned int   width,
                       unsigned int   height,
                       float          downscale_factor)
{
  if (self->tex_width == width &&
      self->tex_height == height &&
      self->downscale_factor == downscale_factor &&
      self->brightness_fb.framebuffer)
    {
      return TRUE;
    }

  return update_fbo (self->cogl_context,
                     &self->brightness_fb,
                     width, height,
                     downscale_factor);
}

static gboolean
update_background_fbo (FbBlurEffect *self,
                       unsigned int   width,
                       unsigned int   height)
{
  if (self->tex_width == width &&
      self->tex_height == height &&
      self->background_fb.framebuffer)
    {
      return TRUE;
    }

  return update_fbo (self->cogl_context,
                     &self->background_fb, width, height, 1.0);
}

static gboolean
update_raw_bg_fbo (FbBlurEffect        *self,
                   ClutterPaintContext *paint_context,
                   ClutterActorBox     *source_actor_box)
{
  CoglFramebuffer *src = clutter_paint_context_get_framebuffer (paint_context);
  if (!src)
    return FALSE;

  float src_w = (float) cogl_framebuffer_get_width (src);
  float src_h = (float) cogl_framebuffer_get_height (src);
  float ax0, ay0, aw, ah;
  clutter_actor_box_get_origin (source_actor_box, &ax0, &ay0);
  clutter_actor_box_get_size (source_actor_box, &aw, &ah);

  const FbGlassPreset *p = &k_glass_presets[CLAMP (self->glass_preset, 0, FB_NUM_GLASS_PRESETS - 1)];
  float bg_pad = (p->frost > 0.01f) ? CLAMP (ceilf (p->frost * 1.5f), 4.f, FB_BG_PAD) : 2.f;

  float px0 = floorf (CLAMP (ax0 - bg_pad, 0.f, src_w));
  float py0 = floorf (CLAMP (ay0 - bg_pad, 0.f, src_h));
  float px1 = ceilf  (CLAMP (ax0 + aw + bg_pad, 0.f, src_w));
  float py1 = ceilf  (CLAMP (ay0 + ah + bg_pad, 0.f, src_h));
  unsigned int pw = (unsigned int) MAX (1.f, ceilf ((px1 - px0) / FB_RAW_DOWNSCALE));
  unsigned int ph = (unsigned int) MAX (1.f, ceilf ((py1 - py0) / FB_RAW_DOWNSCALE));
  float span_w = MAX (1.f, px1 - px0);
  float span_h = MAX (1.f, py1 - py0);

  self->raw_px0 = px0;
  self->raw_py0 = py0;
  self->raw_span_w = span_w;
  self->raw_span_h = span_h;
  self->raw_uv[0] = aw / span_w;
  self->raw_uv[1] = ah / span_h;
  self->raw_uv[2] = (ax0 - px0) / span_w;
  self->raw_uv[3] = (ay0 - py0) / span_h;

  if (self->raw_bg_w == pw &&
      self->raw_bg_h == ph &&
      self->raw_bg_fb.framebuffer)
    {
      return TRUE;
    }

  self->raw_bg_w = pw;
  self->raw_bg_h = ph;
  if (!update_fbo (self->cogl_context, &self->raw_bg_fb, pw, ph, 1.0))
    return FALSE;

  unsigned int hw = MAX (1u, (pw + 1u) / 2u);
  unsigned int hh = MAX (1u, (ph + 1u) / 2u);
  unsigned int qw = MAX (1u, (hw + 1u) / 2u);
  unsigned int qh = MAX (1u, (hh + 1u) / 2u);
  if (self->kw_half_w != hw || self->kw_half_h != hh || !self->kw_half_fb.framebuffer)
    {
      self->kw_half_w = hw;
      self->kw_half_h = hh;
      if (!update_fbo (self->cogl_context, &self->kw_half_fb, hw, hh, 1.0) ||
          !update_fbo (self->cogl_context, &self->kw_out_fb, hw, hh, 1.0))
        return FALSE;
    }
  if (self->kw_q_w != qw || self->kw_q_h != qh || !self->kw_quarter_fb.framebuffer)
    {
      self->kw_q_w = qw;
      self->kw_q_h = qh;
      if (!update_fbo (self->cogl_context, &self->kw_quarter_fb, qw, qh, 1.0))
        return FALSE;
    }
  return TRUE;
}

static gboolean
update_mask_fbo (FbBlurEffect *self,
                 unsigned int   width,
                 unsigned int   height,
                 float          downscale_factor)
{
  if (self->tex_width == width &&
      self->tex_height == height &&
      self->downscale_factor == downscale_factor &&
      self->mask_fb.framebuffer)
  {
    return TRUE;
  }

  return update_fbo (self->cogl_context,
                     &self->mask_fb, width, height, downscale_factor);
}

static void
clear_framebuffer_data (FramebufferData *fb_data)
{
  g_clear_object (&fb_data->texture);
  g_clear_object (&fb_data->framebuffer);
}

static float
calculate_downscale_factor (float width,
                            float height,
                            float radius)
{
  float downscale_factor = 1.0;
  float scaled_width = width;
  float scaled_height = height;
  float scaled_radius = radius;

  /* This is the algorithm used by Firefox; keep downscaling until either the
   * blur radius is lower than the threshold, or the downscaled texture is too
   * small.
   */
  while (scaled_radius > MAX_RADIUS &&
         scaled_width > MIN_DOWNSCALE_SIZE &&
         scaled_height > MIN_DOWNSCALE_SIZE)
    {
      downscale_factor *= 2.f;

      scaled_width = width / downscale_factor;
      scaled_height = height / downscale_factor;
      scaled_radius = radius / downscale_factor;
    }

  return downscale_factor;
}

static void
fb_blur_effect_set_actor (ClutterActorMeta *meta,
                           ClutterActor     *actor)
{
  FbBlurEffect *self = FB_BLUR_EFFECT (meta);
  ClutterActorMetaClass *meta_class;

  meta_class = CLUTTER_ACTOR_META_CLASS (fb_blur_effect_parent_class);
  meta_class->set_actor (meta, actor);

  /* clear out the previous state */
  clear_framebuffer_data (&self->actor_fb);
  clear_framebuffer_data (&self->background_fb);
  clear_framebuffer_data (&self->raw_bg_fb);
  clear_framebuffer_data (&self->kw_half_fb);
  clear_framebuffer_data (&self->kw_quarter_fb);
  clear_framebuffer_data (&self->kw_out_fb);
  clear_framebuffer_data (&self->brightness_fb);
  clear_framebuffer_data (&self->mask_fb);
  self->raw_bg_w = 0;
  self->raw_bg_h = 0;
  self->kw_half_w = 0;
  self->kw_half_h = 0;
  self->kw_q_w = 0;
  self->kw_q_h = 0;
  self->kw_tex = NULL;

  /* we keep a back pointer here, to avoid going through the ActorMeta */
  self->actor = clutter_actor_meta_get_actor (meta);
}

static void
update_actor_box (FbBlurEffect       *self,
                  ClutterPaintContext *paint_context,
                  ClutterActorBox     *source_actor_box)
{
  ClutterStageView *stage_view;
  float box_scale_factor = 1.0f;
  float origin_x, origin_y;
  float width, height;

  switch (self->mode)
    {
    case FB_BLUR_MODE_ACTOR:
      clutter_actor_get_allocation_box (self->actor, source_actor_box);
      break;

    case FB_BLUR_MODE_BACKGROUND:
      stage_view = clutter_paint_context_get_stage_view (paint_context);

      clutter_actor_get_transformed_position (self->actor, &origin_x, &origin_y);
      clutter_actor_get_transformed_size (self->actor, &width, &height);

      if (stage_view)
        {
          MtkRectangle stage_view_layout;

          box_scale_factor = clutter_stage_view_get_scale (stage_view);
          clutter_stage_view_get_layout (stage_view, &stage_view_layout);

          origin_x -= stage_view_layout.x;
          origin_y -= stage_view_layout.y;
        }
      else
        {
          /* If we're drawing off stage, just assume scale = 1, this won't work
           * with stage-view scaling though.
           */
        }

      clutter_actor_box_set_origin (source_actor_box, origin_x, origin_y);
      clutter_actor_box_set_size (source_actor_box, width, height);

      clutter_actor_box_scale (source_actor_box, box_scale_factor);
      break;
    }

  clutter_actor_box_clamp_to_pixel (source_actor_box);
}

static void
add_blurred_pipeline (FbBlurEffect    *self,
                      ClutterPaintNode *node,
                      uint8_t           paint_opacity)
{
  g_autoptr (ClutterPaintNode) pipeline_node = NULL;
  float width, height;

  /* Use the untransformed actor size here, since the framebuffer itself already
   * has the actor transform matrix applied.
   */
  clutter_actor_get_size (self->actor, &width, &height);

  update_brightness (self, paint_opacity);
  update_mask_uniforms (self, width, height);

  pipeline_node = clutter_pipeline_node_new (self->mask_fb.pipeline);
  clutter_paint_node_set_static_name (pipeline_node, "FbBlurEffect (final)");
  clutter_paint_node_add_child (node, pipeline_node);

  clutter_paint_node_add_rectangle (pipeline_node,
                                    &(ClutterActorBox) {
                                      0.f, 0.f,
                                      width,
                                      height,
                                    });
}

static ClutterPaintNode *
create_blur_nodes (FbBlurEffect    *self,
                   ClutterPaintNode *node,
                   uint8_t           paint_opacity)
{
  g_autoptr (ClutterPaintNode) brightness_node = NULL;
  g_autoptr (ClutterPaintNode) blur_node = NULL;
  g_autoptr (ClutterPaintNode) mask_node = NULL;
  float width;
  float height;

  clutter_actor_get_size (self->actor, &width, &height);

  update_mask_uniforms (self, width, height);
  mask_node = clutter_layer_node_new_to_framebuffer (self->mask_fb.framebuffer,
                                                     self->mask_fb.pipeline);
  clutter_paint_node_set_static_name (mask_node, "ShellBlurEffect (mask)");
  clutter_paint_node_add_child (node, mask_node);
  clutter_paint_node_add_rectangle (mask_node,
                                    &(ClutterActorBox) {
                                      0.f, 0.f,
                                      width, height,
                                    });

  update_brightness (self, paint_opacity);
  brightness_node = clutter_layer_node_new_to_framebuffer (self->brightness_fb.framebuffer,
                                                           self->brightness_fb.pipeline);
  clutter_paint_node_set_static_name (brightness_node, "ShellBlurEffect (brightness)");
  clutter_paint_node_add_child (mask_node, brightness_node);
  clutter_paint_node_add_rectangle (brightness_node,
                                    &(ClutterActorBox) {
                                      0.f, 0.f,
                                      cogl_texture_get_width (self->mask_fb.texture),
                                      cogl_texture_get_height (self->mask_fb.texture),
                                    });

  blur_node = clutter_blur_node_new (self->tex_width / self->downscale_factor,
                                     self->tex_height / self->downscale_factor,
                                     self->radius / self->downscale_factor);
  clutter_paint_node_set_static_name (blur_node, "ShellBlurEffect (blur)");
  clutter_paint_node_add_child (brightness_node, blur_node);
  clutter_paint_node_add_rectangle (blur_node,
                                    &(ClutterActorBox) {
                                      0.f, 0.f,
                                      cogl_texture_get_width (self->mask_fb.texture),
                                      cogl_texture_get_height (self->mask_fb.texture),
                                    });

  self->cache_flags |= BLUR_APPLIED;

  return g_steal_pointer (&blur_node);
}

static void
paint_background (FbBlurEffect      *self,
                  ClutterPaintNode    *node,
                  ClutterPaintContext *paint_context,
                  ClutterActorBox     *source_actor_box)
{
  g_autoptr (ClutterPaintNode) background_node = NULL;
  g_autoptr (ClutterPaintNode) blit_node = NULL;
  CoglFramebuffer *src;
  float transformed_x;
  float transformed_y;
  float transformed_width;
  float transformed_height;

  clutter_actor_box_get_origin (source_actor_box,
                                &transformed_x,
                                &transformed_y);
  clutter_actor_box_get_size (source_actor_box,
                              &transformed_width,
                              &transformed_height);

  /* Background layer node */
  background_node =
    clutter_layer_node_new_to_framebuffer (self->background_fb.framebuffer,
                                           self->background_fb.pipeline);
  clutter_paint_node_set_static_name (background_node, "FbBlurEffect (background)");
  clutter_paint_node_add_child (node, background_node);
  clutter_paint_node_add_rectangle (background_node,
                                    &(ClutterActorBox) {
                                      0.f, 0.f,
                                      self->tex_width / self->downscale_factor,
                                      self->tex_height / self->downscale_factor,
                                    });

  /* Blit node */
  src = clutter_paint_context_get_framebuffer (paint_context);
  blit_node = clutter_blit_node_new (src);
  clutter_paint_node_set_static_name (blit_node, "FbBlurEffect (blit)");
  clutter_paint_node_add_child (background_node, blit_node);
  clutter_blit_node_add_blit_rectangle (CLUTTER_BLIT_NODE (blit_node),
                                        transformed_x,
                                        transformed_y,
                                        0, 0,
                                        transformed_width,
                                        transformed_height);

  /* Overscanned unblurred background capture for exterior bezel refraction */
  if (self->liquid_glass > 0.001f &&
      self->raw_bg_fb.framebuffer && self->raw_bg_fb.pipeline &&
      self->raw_bg_w > 0 && self->raw_bg_h > 0)
    {
      g_autoptr (ClutterPaintNode) raw_node = NULL;
      g_autoptr (ClutterPaintNode) raw_blit = NULL;

      raw_node =
        clutter_layer_node_new_to_framebuffer (self->raw_bg_fb.framebuffer,
                                               self->raw_bg_fb.pipeline);
      clutter_paint_node_set_static_name (raw_node, "FbBlurEffect (raw_bg)");
      clutter_paint_node_add_child (node, raw_node);
      clutter_paint_node_add_rectangle (raw_node,
                                        &(ClutterActorBox) {
                                          0.f, 0.f,
                                          (float) self->raw_bg_w,
                                          (float) self->raw_bg_h,
                                        });

      raw_blit = clutter_blit_node_new (src);
      clutter_paint_node_set_static_name (raw_blit, "FbBlurEffect (raw_blit)");
      clutter_paint_node_add_child (raw_node, raw_blit);
      clutter_blit_node_add_blit_rectangle (CLUTTER_BLIT_NODE (raw_blit),
                                            self->raw_px0,
                                            self->raw_py0,
                                            0, 0,
                                            self->raw_span_w,
                                            self->raw_span_h);
    }
}

/* Pipelines used to be built in init(), but the CoglContext is only reachable
 * once the effect is attached to an actor, so build them on first paint. */
static gboolean
ensure_pipelines (FbBlurEffect        *self,
                  ClutterPaintContext *paint_context)
{
  if (G_LIKELY (self->actor_fb.pipeline &&
                self->background_fb.pipeline &&
                self->raw_bg_fb.pipeline &&
                self->brightness_fb.pipeline &&
                self->mask_fb.pipeline &&
                self->kw_down1_pipe &&
                self->kw_down2_pipe &&
                self->kw_up_pipe))
    return TRUE;

  if (!self->cogl_context)
    self->cogl_context = get_cogl_context (self, paint_context);

  if (!self->cogl_context)
    return FALSE;

  g_clear_object (&self->actor_fb.pipeline);
  g_clear_object (&self->background_fb.pipeline);
  g_clear_object (&self->raw_bg_fb.pipeline);
  g_clear_object (&self->brightness_fb.pipeline);
  g_clear_object (&self->mask_fb.pipeline);
  g_clear_object (&self->kw_down1_pipe);
  g_clear_object (&self->kw_down2_pipe);
  g_clear_object (&self->kw_up_pipe);
  g_clear_object (&self->kw_half_fb.pipeline);
  g_clear_object (&self->kw_quarter_fb.pipeline);
  g_clear_object (&self->kw_out_fb.pipeline);

  self->actor_fb.pipeline = create_base_pipeline (self->cogl_context);
  self->background_fb.pipeline = create_base_pipeline (self->cogl_context);
  self->raw_bg_fb.pipeline = create_base_pipeline (self->cogl_context);
  /* raw_bg_fb is an offscreen capture only — never composite its padded box
   * onto the parent framebuffer. Premultiplied (0,0,0,0) is an exact no-op. */
  {
    CoglColor zero;
    cogl_color_init_from_4f (&zero, 0.f, 0.f, 0.f, 0.f);
    cogl_pipeline_set_color (self->raw_bg_fb.pipeline, &zero);
  }
  self->brightness_fb.pipeline = create_brightness_pipeline (self->cogl_context);
  self->mask_fb.pipeline = create_mask_pipeline (self->cogl_context);
  self->kw_down1_pipe = create_kawase_pipeline (self->cogl_context, FALSE);
  self->kw_down2_pipe = create_kawase_pipeline (self->cogl_context, FALSE);
  self->kw_up_pipe = create_kawase_pipeline (self->cogl_context, TRUE);
  self->kw_half_fb.pipeline = create_base_pipeline (self->cogl_context);
  self->kw_quarter_fb.pipeline = create_base_pipeline (self->cogl_context);
  self->kw_out_fb.pipeline = create_base_pipeline (self->cogl_context);
  {
    CoglColor zero;
    cogl_color_init_from_4f (&zero, 0.f, 0.f, 0.f, 0.f);
    cogl_pipeline_set_color (self->kw_half_fb.pipeline, &zero);
    cogl_pipeline_set_color (self->kw_quarter_fb.pipeline, &zero);
    cogl_pipeline_set_color (self->kw_out_fb.pipeline, &zero);
  }
  self->kw_down1_hp_uniform = cogl_pipeline_get_uniform_location (self->kw_down1_pipe, "u_hp");
  self->kw_down2_hp_uniform = cogl_pipeline_get_uniform_location (self->kw_down2_pipe, "u_hp");
  self->kw_up_hp_uniform = cogl_pipeline_get_uniform_location (self->kw_up_pipe, "u_hp");

  if (!self->actor_fb.pipeline || !self->background_fb.pipeline ||
      !self->raw_bg_fb.pipeline || !self->brightness_fb.pipeline ||
      !self->mask_fb.pipeline)
    return FALSE;

  self->brightness_uniform =
    cogl_pipeline_get_uniform_location (self->brightness_fb.pipeline, "brightness");
  self->mask_geom_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_geom");
  self->mask_curve_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_curve");
  self->mask_size_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_size");
  self->mask_raw_uv_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_raw_uv");
  self->mask_glass_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_glass");
  self->mask_has_raw_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_has_raw");
  self->mask_bright_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_bright");
  self->mask_opt0_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_opt0");
  self->mask_opt1_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_opt1");
  self->mask_tint_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_tint");
  self->mask_rim_w_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_rim_w");
  self->mask_rim_b_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_rim_b");
  self->mask_ish_u_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_ish_u");
  self->mask_ish_uc_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_ish_uc");
  self->mask_ish_l_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_ish_l");
  self->mask_ish_lc_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_ish_lc");
  self->mask_ublur0_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_ublur0");
  self->mask_ublur1_uniform =
    cogl_pipeline_get_uniform_location (self->mask_fb.pipeline, "u_ublur1");
  self->mask_cache_valid = FALSE;
  self->cache_layer0_tex = NULL;

  return TRUE;
}

static gboolean
update_framebuffers (FbBlurEffect       *self,
                     ClutterPaintContext *paint_context,
                     ClutterActorBox     *source_actor_box)
{
  gboolean updated = FALSE;
  float downscale_factor;
  float height = -1;
  float width = -1;

  clutter_actor_box_get_size (source_actor_box, &width, &height);

  downscale_factor = calculate_downscale_factor (width, height, self->radius);

  if (self->mode == FB_BLUR_MODE_BACKGROUND)
    {
      if (self->liquid_glass >= 0.999f)
        {
          /* Full Liquid Glass fast path: skip actor_fb, background_fb,
           * brightness_fb, mask_fb, and clutter_blur_node completely. */
          updated = update_raw_bg_fbo (self, paint_context, source_actor_box);
        }
      else
        {
          updated = update_brightness_fbo (self, width, height, downscale_factor) &&
                    update_mask_fbo (self, width, height, downscale_factor) &&
                    update_background_fbo (self, width, height);
          if (self->liquid_glass > 0.001f)
            updated = updated && update_raw_bg_fbo (self, paint_context, source_actor_box);
        }
    }
  else
    {
      updated = update_actor_fbo (self, width, height, downscale_factor) &&
                update_brightness_fbo (self, width, height, downscale_factor) &&
                update_mask_fbo (self, width, height, downscale_factor);
    }

  self->tex_width = width;
  self->tex_height = height;
  self->downscale_factor = downscale_factor;

  return updated;
}

static void
add_actor_node (FbBlurEffect    *self,
                ClutterPaintNode *node,
                int               opacity)
{
  g_autoptr (ClutterPaintNode) actor_node = NULL;

  actor_node = clutter_actor_node_new (self->actor, opacity);
  clutter_paint_node_add_child (node, actor_node);
}

static void
paint_actor_offscreen (FbBlurEffect           *self,
                       ClutterPaintNode        *node,
                       ClutterEffectPaintFlags  flags)
{
  gboolean actor_dirty;

  actor_dirty = (flags & CLUTTER_EFFECT_PAINT_ACTOR_DIRTY) != 0;

  /* The actor offscreen framebuffer is updated already */
  if (actor_dirty || !(self->cache_flags & ACTOR_PAINTED))
    {
      g_autoptr (ClutterPaintNode) transform_node = NULL;
      g_autoptr (ClutterPaintNode) layer_node = NULL;
      graphene_matrix_t transform;

      /* Layer node */
      layer_node = clutter_layer_node_new_to_framebuffer (self->actor_fb.framebuffer,
                                                          self->actor_fb.pipeline);
      clutter_paint_node_set_static_name (layer_node, "FbBlurEffect (actor offscreen)");
      clutter_paint_node_add_child (node, layer_node);
      clutter_paint_node_add_rectangle (layer_node,
                                        &(ClutterActorBox) {
                                          0.f, 0.f,
                                          self->tex_width / self->downscale_factor,
                                          self->tex_height / self->downscale_factor,
                                        });

      /* Transform node */
      graphene_matrix_init_scale (&transform,
                                  1.f / self->downscale_factor,
                                  1.f / self->downscale_factor,
                                  1.f);
      transform_node = clutter_transform_node_new (&transform);
      clutter_paint_node_set_static_name (transform_node, "FbBlurEffect (downscale)");
      clutter_paint_node_add_child (layer_node, transform_node);

      /* Actor node */
      add_actor_node (self, transform_node, 255);

      self->cache_flags |= ACTOR_PAINTED;
    }
  else
    {
      g_autoptr (ClutterPaintNode) pipeline_node = NULL;

      pipeline_node = clutter_pipeline_node_new (self->actor_fb.pipeline);
      clutter_paint_node_set_static_name (pipeline_node,
                                          "FbBlurEffect (actor texture)");
      clutter_paint_node_add_child (node, pipeline_node);
      clutter_paint_node_add_rectangle (pipeline_node,
                                        &(ClutterActorBox) {
                                          0.f, 0.f,
                                          self->tex_width / self->downscale_factor,
                                          self->tex_height / self->downscale_factor,
                                        });
    }
}

static gboolean
needs_repaint (FbBlurEffect         *self,
               ClutterEffectPaintFlags  flags)
{
  gboolean actor_cached;
  gboolean blur_cached;
  gboolean actor_dirty;

  actor_dirty = (flags & CLUTTER_EFFECT_PAINT_ACTOR_DIRTY) != 0;
  blur_cached = (self->cache_flags & BLUR_APPLIED) != 0;
  actor_cached = (self->cache_flags & ACTOR_PAINTED) != 0;

  switch (self->mode)
    {
    case FB_BLUR_MODE_ACTOR:
      return actor_dirty || !blur_cached || !actor_cached;

    case FB_BLUR_MODE_BACKGROUND:
      return TRUE;
    }

  return TRUE;
}

static void
fb_blur_effect_paint_node (ClutterEffect           *effect,
                              ClutterPaintNode        *node,
                              ClutterPaintContext     *paint_context,
                              ClutterEffectPaintFlags  flags)
{
  FbBlurEffect *self = FB_BLUR_EFFECT (effect);
  uint8_t paint_opacity;

  g_assert (self->actor != NULL);

  if (!ensure_pipelines (self, paint_context))
    goto fail;

  if (self->radius > 0)
    {
      g_autoptr (ClutterPaintNode) blur_node = NULL;
      float actor_w = 0.f, actor_h = 0.f;

      paint_opacity = clutter_actor_get_paint_opacity (self->actor);
      clutter_actor_get_size (self->actor, &actor_w, &actor_h);
      if (paint_opacity == 0 || actor_w < 1.f || actor_h < 1.f)
        goto fail;

      if (needs_repaint (self, flags))
        {
          ClutterActorBox source_actor_box;
          float box_w = 0.f, box_h = 0.f;

          update_actor_box (self, paint_context, &source_actor_box);
          clutter_actor_box_get_size (&source_actor_box, &box_w, &box_h);
          if (box_w < 1.f || box_h < 1.f)
            goto fail;

          /* Failing to create or update the offscreen framebuffers prevents
           * the entire effect to be applied.
           */
          if (!update_framebuffers (self, paint_context, &source_actor_box))
            goto fail;

          if (self->mode == FB_BLUR_MODE_BACKGROUND &&
              self->liquid_glass >= 0.999f &&
              self->raw_bg_fb.framebuffer &&
              self->raw_bg_fb.texture)
            {
              g_autoptr (ClutterPaintNode) raw_node = NULL;
              g_autoptr (ClutterPaintNode) raw_blur = NULL;
              g_autoptr (ClutterPaintNode) raw_blit = NULL;
              g_autoptr (ClutterPaintNode) glass_node = NULL;
              CoglFramebuffer *src = clutter_paint_context_get_framebuffer (paint_context);
              CoglColor color;

              /* 1. Capture overscanned background with Frost 4 blur */
              raw_node =
                clutter_layer_node_new_to_framebuffer (self->raw_bg_fb.framebuffer,
                                                       self->raw_bg_fb.pipeline);
              clutter_paint_node_set_static_name (raw_node, "FbBlurEffect (raw_bg fast)");
              clutter_paint_node_add_child (node, raw_node);
              clutter_paint_node_add_rectangle (raw_node,
                                                &(ClutterActorBox) {
                                                  0.f, 0.f,
                                                  (float) self->raw_bg_w,
                                                  (float) self->raw_bg_h,
                                                });

              {
                float frost_r = k_glass_presets[CLAMP (self->glass_preset, 0, FB_NUM_GLASS_PRESETS - 1)].frost / FB_RAW_DOWNSCALE;
                raw_blit = clutter_blit_node_new (src);
                clutter_paint_node_set_static_name (raw_blit, "FbBlurEffect (raw_blit fast)");
                clutter_blit_node_add_blit_rectangle (CLUTTER_BLIT_NODE (raw_blit),
                                                      self->raw_px0,
                                                      self->raw_py0,
                                                      0, 0,
                                                      self->raw_span_w,
                                                      self->raw_span_h);
                clutter_paint_node_add_child (raw_node, raw_blit);

                /* Dual-Kawase half/quarter-res pyramid (8.5x-11x fewer taps than full-res Gaussian). */
                self->kw_tex = self->raw_bg_fb.texture;
                if (frost_r > 0.01f &&
                    self->kw_half_fb.framebuffer &&
                    self->kw_quarter_fb.framebuffer &&
                    self->kw_out_fb.framebuffer)
                  {
                    g_autoptr (ClutterPaintNode) d1_layer = NULL;
                    g_autoptr (ClutterPaintNode) d1_draw = NULL;
                    float off_s = CLAMP (frost_r * 0.08f, 0.5f, 1.0f);
                    float hp1[2] = { off_s / MAX (1.f, (float) self->raw_bg_w),
                                     off_s / MAX (1.f, (float) self->raw_bg_h) };
                    cogl_pipeline_set_layer_texture (self->kw_down1_pipe, 0, self->raw_bg_fb.texture);
                    if (self->kw_down1_hp_uniform > -1)
                      cogl_pipeline_set_uniform_float (self->kw_down1_pipe, self->kw_down1_hp_uniform, 2, 1, hp1);
                    d1_layer = clutter_layer_node_new_to_framebuffer (self->kw_half_fb.framebuffer,
                                                                      self->kw_half_fb.pipeline);
                    clutter_paint_node_set_static_name (d1_layer, "FbBlurEffect (kw_down1)");
                    clutter_paint_node_add_child (node, d1_layer);
                    clutter_paint_node_add_rectangle (d1_layer, &(ClutterActorBox){ 0.f, 0.f, (float) self->kw_half_w, (float) self->kw_half_h });
                    d1_draw = clutter_pipeline_node_new (self->kw_down1_pipe);
                    clutter_paint_node_add_child (d1_layer, d1_draw);
                    clutter_paint_node_add_rectangle (d1_draw, &(ClutterActorBox){ 0.f, 0.f, (float) self->kw_half_w, (float) self->kw_half_h });
                    self->kw_tex = self->kw_half_fb.texture;

                    if (frost_r >= 8.0f)
                      {
                        g_autoptr (ClutterPaintNode) d2_layer = NULL;
                        g_autoptr (ClutterPaintNode) d2_draw = NULL;
                        g_autoptr (ClutterPaintNode) u1_layer = NULL;
                        g_autoptr (ClutterPaintNode) u1_draw = NULL;
                        float off2 = CLAMP (frost_r * 0.05f, 0.5f, 0.85f);
                        float hp2[2] = { off2 / MAX (1.f, (float) self->kw_half_w),
                                         off2 / MAX (1.f, (float) self->kw_half_h) };
                        cogl_pipeline_set_layer_texture (self->kw_down2_pipe, 0, self->kw_half_fb.texture);
                        if (self->kw_down2_hp_uniform > -1)
                          cogl_pipeline_set_uniform_float (self->kw_down2_pipe, self->kw_down2_hp_uniform, 2, 1, hp2);
                        d2_layer = clutter_layer_node_new_to_framebuffer (self->kw_quarter_fb.framebuffer,
                                                                          self->kw_quarter_fb.pipeline);
                        clutter_paint_node_set_static_name (d2_layer, "FbBlurEffect (kw_down2)");
                        clutter_paint_node_add_child (node, d2_layer);
                        clutter_paint_node_add_rectangle (d2_layer, &(ClutterActorBox){ 0.f, 0.f, (float) self->kw_q_w, (float) self->kw_q_h });
                        d2_draw = clutter_pipeline_node_new (self->kw_down2_pipe);
                        clutter_paint_node_add_child (d2_layer, d2_draw);
                        clutter_paint_node_add_rectangle (d2_draw, &(ClutterActorBox){ 0.f, 0.f, (float) self->kw_q_w, (float) self->kw_q_h });

                        float hpu[2] = { 0.5f / MAX (1.f, (float) self->kw_q_w),
                                         0.5f / MAX (1.f, (float) self->kw_q_h) };
                        cogl_pipeline_set_layer_texture (self->kw_up_pipe, 0, self->kw_quarter_fb.texture);
                        if (self->kw_up_hp_uniform > -1)
                          cogl_pipeline_set_uniform_float (self->kw_up_pipe, self->kw_up_hp_uniform, 2, 1, hpu);
                        u1_layer = clutter_layer_node_new_to_framebuffer (self->kw_out_fb.framebuffer,
                                                                          self->kw_out_fb.pipeline);
                        clutter_paint_node_set_static_name (u1_layer, "FbBlurEffect (kw_up)");
                        clutter_paint_node_add_child (node, u1_layer);
                        clutter_paint_node_add_rectangle (u1_layer, &(ClutterActorBox){ 0.f, 0.f, (float) self->kw_half_w, (float) self->kw_half_h });
                        u1_draw = clutter_pipeline_node_new (self->kw_up_pipe);
                        clutter_paint_node_add_child (u1_layer, u1_draw);
                        clutter_paint_node_add_rectangle (u1_draw, &(ClutterActorBox){ 0.f, 0.f, (float) self->kw_half_w, (float) self->kw_half_h });
                        self->kw_tex = self->kw_out_fb.texture;
                      }
                  }
              }

              /* 2. Draw Liquid Glass shader directly to parent framebuffer */
              cogl_color_init_from_4f (&color,
                                       paint_opacity / 255.0f, paint_opacity / 255.0f,
                                       paint_opacity / 255.0f, paint_opacity / 255.0f);
              cogl_pipeline_set_color (self->mask_fb.pipeline, &color);
              {
                CoglTexture *use_tex = self->kw_tex ? self->kw_tex : self->raw_bg_fb.texture;
                if (self->cache_layer0_tex != use_tex)
                  {
                    cogl_pipeline_set_layer_texture (self->mask_fb.pipeline, 0, use_tex);
                    self->cache_layer0_tex = use_tex;
                  }
              }
              update_mask_uniforms (self, actor_w, actor_h);

              glass_node = clutter_pipeline_node_new (self->mask_fb.pipeline);
              clutter_paint_node_set_static_name (glass_node, "FbBlurEffect (glass fast)");
              clutter_paint_node_add_child (node, glass_node);
              clutter_paint_node_add_rectangle (glass_node,
                                                &(ClutterActorBox) {
                                                  0.f, 0.f,
                                                  actor_w,
                                                  actor_h,
                                                });
            }
          else
            {
              CoglColor white;
              cogl_color_init_from_4f (&white, 1.f, 1.f, 1.f, 1.f);
              cogl_pipeline_set_color (self->mask_fb.pipeline, &white);

              blur_node = create_blur_nodes (self, node, paint_opacity);

              switch (self->mode)
                {
                case FB_BLUR_MODE_ACTOR:
                  paint_actor_offscreen (self, blur_node, flags);
                  break;

                case FB_BLUR_MODE_BACKGROUND:
                  paint_background (self, blur_node, paint_context, &source_actor_box);
                  break;
                }
            }
        }
      else
        {
          /* Use the cached pipeline if no repaint is needed */
          add_blurred_pipeline (self, node, paint_opacity);
        }

      /* Background blur needs to paint the actor after painting the blurred
       * background.
       */
      switch (self->mode)
        {
        case FB_BLUR_MODE_ACTOR:
          break;

        case FB_BLUR_MODE_BACKGROUND:
          add_actor_node (self, node, -1);
          break;
        }

      return;
    }

fail:
  /* When no blur is applied, or the offscreen framebuffers
   * couldn't be created, fallback to simply painting the actor.
   */
  add_actor_node (self, node, -1);
}

static void
fb_blur_effect_finalize (GObject *object)
{
  FbBlurEffect *self = (FbBlurEffect *)object;

  clear_framebuffer_data (&self->actor_fb);
  clear_framebuffer_data (&self->background_fb);
  clear_framebuffer_data (&self->raw_bg_fb);
  clear_framebuffer_data (&self->brightness_fb);
  clear_framebuffer_data (&self->mask_fb);

  g_clear_object (&self->actor_fb.pipeline);
  g_clear_object (&self->background_fb.pipeline);
  g_clear_object (&self->raw_bg_fb.pipeline);
  g_clear_object (&self->brightness_fb.pipeline);
  g_clear_object (&self->mask_fb.pipeline);
  g_clear_object (&self->kw_down1_pipe);
  g_clear_object (&self->kw_down2_pipe);
  g_clear_object (&self->kw_up_pipe);
  g_clear_object (&self->kw_half_fb.pipeline);
  g_clear_object (&self->kw_quarter_fb.pipeline);
  g_clear_object (&self->kw_out_fb.pipeline);

  G_OBJECT_CLASS (fb_blur_effect_parent_class)->finalize (object);
}

static void
fb_blur_effect_get_property (GObject    *object,
                                guint       prop_id,
                                GValue     *value,
                                GParamSpec *pspec)
{
  FbBlurEffect *self = FB_BLUR_EFFECT (object);

  switch (prop_id)
    {
    case PROP_RADIUS:
      g_value_set_int (value, self->radius);
      break;

    case PROP_BRIGHTNESS:
      g_value_set_float (value, self->brightness);
      break;

    case PROP_MODE:
      g_value_set_enum (value, self->mode);
      break;

    case PROP_CORNER_RADIUS:
      g_value_set_float (value, self->corner_radius);
      break;

    case PROP_CORNER_SMOOTHING:
      g_value_set_float (value, self->corner_smoothing);
      break;

    case PROP_LIQUID_GLASS:
      g_value_set_float (value, self->liquid_glass);
      break;

    case PROP_GLASS_PRESET:
      g_value_set_int (value, self->glass_preset);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
fb_blur_effect_set_property (GObject      *object,
                                guint         prop_id,
                                const GValue *value,
                                GParamSpec   *pspec)
{
  FbBlurEffect *self = FB_BLUR_EFFECT (object);

  switch (prop_id)
    {
    case PROP_RADIUS:
      fb_blur_effect_set_radius (self, g_value_get_int (value));
      break;

    case PROP_BRIGHTNESS:
      fb_blur_effect_set_brightness (self, g_value_get_float (value));
      break;

    case PROP_MODE:
      fb_blur_effect_set_mode (self, g_value_get_enum (value));
      break;

    case PROP_CORNER_RADIUS:
      fb_blur_effect_set_corner_radius (self, g_value_get_float (value));
      break;

    case PROP_CORNER_SMOOTHING:
      fb_blur_effect_set_corner_smoothing (self, g_value_get_float (value));
      break;

    case PROP_LIQUID_GLASS:
      fb_blur_effect_set_liquid_glass (self, g_value_get_float (value));
      break;

    case PROP_GLASS_PRESET:
      fb_blur_effect_set_glass_preset (self, g_value_get_int (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
fb_blur_effect_class_init (FbBlurEffectClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  ClutterActorMetaClass *meta_class = CLUTTER_ACTOR_META_CLASS (klass);
  ClutterEffectClass *effect_class = CLUTTER_EFFECT_CLASS (klass);

  object_class->finalize = fb_blur_effect_finalize;
  object_class->get_property = fb_blur_effect_get_property;
  object_class->set_property = fb_blur_effect_set_property;

  meta_class->set_actor = fb_blur_effect_set_actor;

  effect_class->paint_node = fb_blur_effect_paint_node;

  properties[PROP_RADIUS] =
    g_param_spec_int ("radius", NULL, NULL,
                      0, G_MAXINT, 0,
                      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  properties[PROP_BRIGHTNESS] =
    g_param_spec_float ("brightness", NULL, NULL,
                        0.f, 1.f, 1.f,
                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  properties[PROP_MODE] =
    g_param_spec_enum ("mode", NULL, NULL,
                       FB_TYPE_BLUR_MODE,
                       FB_BLUR_MODE_ACTOR,
                       G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  properties[PROP_CORNER_RADIUS] =
    g_param_spec_float ("corner-radius", NULL, NULL,
                        0.f, G_MAXFLOAT, 0.f,
                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  properties[PROP_CORNER_SMOOTHING] =
    g_param_spec_float ("corner-smoothing", NULL, NULL,
                        0.f, 1.f, 0.6f,
                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  properties[PROP_LIQUID_GLASS] =
    g_param_spec_float ("liquid-glass", NULL, NULL,
                        0.f, 1.f, 0.f,
                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  properties[PROP_GLASS_PRESET] =
    g_param_spec_int ("glass-preset", NULL, NULL,
                      0, FB_NUM_GLASS_PRESETS - 1, 0,
                      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  g_object_class_install_properties (object_class, N_PROPS, properties);
}

static void
fb_blur_effect_init (FbBlurEffect *self)
{
  self->mode = FB_BLUR_MODE_ACTOR;
  self->radius = 0;
  self->brightness = 1.f;
  self->corner_radius = 0.f;
  self->corner_smoothing = 0.6f;
  self->liquid_glass = 0.f;
  self->glass_preset = 0;

  /* The pipelines are created lazily in ensure_pipelines(), once the effect
   * has an actor and the CoglContext can be reached. */
  self->brightness_uniform = -1;
  self->mask_geom_uniform = -1;
  self->mask_curve_uniform = -1;
  self->mask_size_uniform = -1;
  self->mask_raw_uv_uniform = -1;
  self->mask_glass_uniform = -1;
  self->mask_has_raw_uniform = -1;
  self->mask_bright_uniform = -1;
  self->mask_opt0_uniform = -1;
  self->mask_opt1_uniform = -1;
  self->mask_tint_uniform = -1;
  self->mask_rim_w_uniform = -1;
  self->mask_rim_b_uniform = -1;
  self->mask_ish_u_uniform = -1;
  self->mask_ish_uc_uniform = -1;
  self->mask_ish_l_uniform = -1;
  self->mask_ish_lc_uniform = -1;
  self->mask_ublur0_uniform = -1;
  self->mask_ublur1_uniform = -1;
  self->raw_uv[0] = 1.f;
  self->raw_uv[1] = 1.f;
  self->raw_uv[2] = 0.f;
  self->raw_uv[3] = 0.f;
  self->mask_cache_valid = FALSE;
  self->cache_raw_tex = NULL;
  self->cache_layer0_tex = NULL;
}

FbBlurEffect *
fb_blur_effect_new (void)
{
  return g_object_new (FB_TYPE_BLUR_EFFECT, NULL);
}

int
fb_blur_effect_get_radius (FbBlurEffect *self)
{
  g_return_val_if_fail (FB_IS_BLUR_EFFECT (self), 0);

  return self->radius;
}

void
fb_blur_effect_set_radius (FbBlurEffect *self,
                              int           radius)
{
  g_return_if_fail (FB_IS_BLUR_EFFECT (self));

  if (self->radius == radius)
    return;

  self->radius = radius;
  self->cache_flags &= ~BLUR_APPLIED;

  if (self->actor)
    clutter_effect_queue_repaint (CLUTTER_EFFECT (self));

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_RADIUS]);
}

float
fb_blur_effect_get_brightness (FbBlurEffect *self)
{
  g_return_val_if_fail (FB_IS_BLUR_EFFECT (self), -1);

  return self->brightness;
}

void
fb_blur_effect_set_brightness (FbBlurEffect *self,
                                  float            brightness)
{
  g_return_if_fail (FB_IS_BLUR_EFFECT (self));

  if (self->brightness == brightness)
    return;

  self->brightness = brightness;
  self->cache_flags &= ~BLUR_APPLIED;

  if (self->actor)
    clutter_effect_queue_repaint (CLUTTER_EFFECT (self));

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_BRIGHTNESS]);
}

FbBlurMode
fb_blur_effect_get_mode (FbBlurEffect *self)
{
  g_return_val_if_fail (FB_IS_BLUR_EFFECT (self), FB_BLUR_MODE_ACTOR);

  return self->mode;
}

void
fb_blur_effect_set_mode (FbBlurEffect *self,
                            FbBlurMode    mode)
{
  g_return_if_fail (FB_IS_BLUR_EFFECT (self));

  if (self->mode == mode)
    return;

  self->mode = mode;
  self->cache_flags &= ~BLUR_APPLIED;

  switch (mode)
    {
    case FB_BLUR_MODE_ACTOR:
      clear_framebuffer_data (&self->background_fb);
      break;

    case FB_BLUR_MODE_BACKGROUND:
    default:
      /* Do nothing */
      break;
    }

  if (self->actor)
    clutter_effect_queue_repaint (CLUTTER_EFFECT (self));

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_MODE]);
}

float
fb_blur_effect_get_corner_radius (FbBlurEffect *self)
{
  g_return_val_if_fail (FB_IS_BLUR_EFFECT (self), 0.f);
  return self->corner_radius;
}

void
fb_blur_effect_set_corner_radius (FbBlurEffect *self,
                                     float          corner_radius)
{
  g_return_if_fail (FB_IS_BLUR_EFFECT (self));

  if (self->corner_radius == corner_radius)
    return;

  self->corner_radius = MAX (0.f, corner_radius);
  self->cache_flags &= ~BLUR_APPLIED;

  if (self->actor)
    clutter_effect_queue_repaint (CLUTTER_EFFECT (self));

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_CORNER_RADIUS]);
}

float
fb_blur_effect_get_corner_smoothing (FbBlurEffect *self)
{
  g_return_val_if_fail (FB_IS_BLUR_EFFECT (self), 0.f);
  return self->corner_smoothing;
}

void
fb_blur_effect_set_corner_smoothing (FbBlurEffect *self,
                                     float         corner_smoothing)
{
  g_return_if_fail (FB_IS_BLUR_EFFECT (self));

  float clamped = CLAMP (corner_smoothing, 0.f, 1.f);
  if (self->corner_smoothing == clamped)
    return;

  self->corner_smoothing = clamped;
  self->cache_flags &= ~BLUR_APPLIED;

  if (self->actor)
    clutter_effect_queue_repaint (CLUTTER_EFFECT (self));

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_CORNER_SMOOTHING]);
}

float
fb_blur_effect_get_liquid_glass (FbBlurEffect *self)
{
  g_return_val_if_fail (FB_IS_BLUR_EFFECT (self), 0.f);
  return self->liquid_glass;
}

void
fb_blur_effect_set_liquid_glass (FbBlurEffect *self,
                                 float         liquid_glass)
{
  g_return_if_fail (FB_IS_BLUR_EFFECT (self));

  float clamped = CLAMP (liquid_glass, 0.f, 1.f);
  if (self->liquid_glass == clamped)
    return;

  self->liquid_glass = clamped;
  self->cache_flags &= ~BLUR_APPLIED;

  if (self->actor)
    clutter_effect_queue_repaint (CLUTTER_EFFECT (self));

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_LIQUID_GLASS]);
}

int
fb_blur_effect_get_glass_preset (FbBlurEffect *self)
{
  g_return_val_if_fail (FB_IS_BLUR_EFFECT (self), 0);
  return self->glass_preset;
}

void
fb_blur_effect_set_glass_preset (FbBlurEffect *self,
                                 int           glass_preset)
{
  g_return_if_fail (FB_IS_BLUR_EFFECT (self));

  int clamped = CLAMP (glass_preset, 0, FB_NUM_GLASS_PRESETS - 1);
  if (self->glass_preset == clamped)
    return;

  self->glass_preset = clamped;
  self->cache_flags &= ~BLUR_APPLIED;

  if (self->actor)
    clutter_effect_queue_repaint (CLUTTER_EFFECT (self));

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_GLASS_PRESET]);
}
