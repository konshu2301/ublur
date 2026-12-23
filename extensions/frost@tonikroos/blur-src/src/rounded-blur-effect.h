/* rounded-blur-effect.h
 *
 * Copyright 2025 GNOME Rounded Blur
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <clutter/clutter.h>

G_BEGIN_DECLS

typedef enum
{
  FB_BLUR_MODE_ACTOR,
  FB_BLUR_MODE_BACKGROUND,
} FbBlurMode;

#define FB_TYPE_BLUR_EFFECT (fb_blur_effect_get_type())
#define FB_TYPE_BLUR_MODE (fb_blur_mode_get_type())

G_DECLARE_FINAL_TYPE (FbBlurEffect, fb_blur_effect, FB, BLUR_EFFECT, ClutterEffect)

GType fb_blur_mode_get_type (void) G_GNUC_CONST;

FbBlurEffect *fb_blur_effect_new (void);

int fb_blur_effect_get_radius (FbBlurEffect *self);
void fb_blur_effect_set_radius (FbBlurEffect *self,
                                int           radius);

float fb_blur_effect_get_brightness (FbBlurEffect *self);
void fb_blur_effect_set_brightness (FbBlurEffect *self,
                                    float         brightness);

FbBlurMode fb_blur_effect_get_mode (FbBlurEffect *self);
void fb_blur_effect_set_mode (FbBlurEffect *self,
                              FbBlurMode    mode);

float fb_blur_effect_get_corner_radius (FbBlurEffect *self);
void fb_blur_effect_set_corner_radius (FbBlurEffect *self,
                                       float         corner_radius);

float fb_blur_effect_get_corner_smoothing (FbBlurEffect *self);
void fb_blur_effect_set_corner_smoothing (FbBlurEffect *self,
                                          float         corner_smoothing);

float fb_blur_effect_get_liquid_glass (FbBlurEffect *self);
void fb_blur_effect_set_liquid_glass (FbBlurEffect *self,
                                      float         liquid_glass);

int fb_blur_effect_get_glass_preset (FbBlurEffect *self);
void fb_blur_effect_set_glass_preset (FbBlurEffect *self,
                                      int           glass_preset);

G_END_DECLS
