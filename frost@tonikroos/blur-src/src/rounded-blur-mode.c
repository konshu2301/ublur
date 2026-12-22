/* rounded-blur-mode.c
 *
 * Copyright 2025 GNOME Rounded Blur
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "rounded-blur-effect.h"

GType
fb_blur_mode_get_type (void)
{
  static GType etype = 0;
  if (G_UNLIKELY (etype == 0))
    {
      static const GEnumValue values[] = {
        { FB_BLUR_MODE_ACTOR, "FB_BLUR_MODE_ACTOR", "actor" },
        { FB_BLUR_MODE_BACKGROUND, "FB_BLUR_MODE_BACKGROUND", "background" },
        { 0, NULL, NULL }
      };
      etype = g_enum_register_static (g_intern_static_string ("FbBlurMode"), values);
    }
  return etype;
}
