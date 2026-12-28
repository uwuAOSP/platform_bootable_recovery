/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "minui/minui.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

enum class TransitionType {
  kPush,       // Forward navigation: new page slides in from right with parallax scrim.
  kPop,        // Back navigation: current page slides out to right revealing previous page.
  kSlideUp,    // Modal enter (e.g. Terminal): new page slides up from bottom.
  kSlideDown,  // Modal exit: current page slides down revealing underlying page.
};

class PageTransition {
 public:
  // Composites a single transition frame at normalized linear progress [0.0, 1.0].
  static void Composite(const GRSurface* from, const GRSurface* to, TransitionType type,
                        float progress);

  // Plays a frame-paced M3 Emphasized Decelerate transition using gr_flip().
  static void Play(const GRSurface* from, const GRSurface* to, TransitionType type,
                   int duration_ms = 240);

  // Composites a single Material 3 Ripple frame (matching AndroidX RippleAnimation.kt) at |elapsed_ms|.
  static void CompositeRipple(const GRSurface* base, Rect bounds, int corner_radius, int touch_x,
                              int touch_y, float elapsed_ms, float scale = 3.0f);

  // Plays a snappy Material 3 bounded ripple on |bounds| starting at (touch_x, touch_y).
  static void PlayRipple(const GRSurface* base, Rect bounds, int corner_radius, int touch_x,
                         int touch_y, float scale = 3.0f);
};

}  // namespace recovery_ui::ui
