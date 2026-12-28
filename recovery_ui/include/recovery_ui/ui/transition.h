/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "minui/minui.h"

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
};

}  // namespace recovery_ui::ui
