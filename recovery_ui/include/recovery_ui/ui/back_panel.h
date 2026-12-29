/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "minui/minui.h"
#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

struct BackPanelState {
  bool active = false;
  bool from_left = true;
  int touch_y = 0;
  float pull_px = 0.0f;      // Inward horizontal pull distance in px.
  bool triggered = false;    // Crossed AOSP 16dp staticTriggerThreshold.
  float committed_t = 0.0f;  // 0.0 = dragging, 0.0..1.0 = committed slide-out & fade.
};

// Damped spring state for authentic AOSP EdgePanelParams.kt bouncy pop-out transitions.
struct BackPanelSpring {
  float pos = 0.0f;
  float vel = 0.0f;

  void Snap(float v) {
    pos = v;
    vel = 0.0f;
  }
  void Step(float target, float stiffness, float damping_ratio, float dt_sec);
};

struct BackPanelAnimator {
  bool initialized = false;
  BackPanelSpring margin_dp;
  BackPanelSpring bg_w_dp;
  BackPanelSpring bg_h_dp;
  BackPanelSpring edge_r_dp;
  BackPanelSpring far_r_dp;
  BackPanelSpring arrow_len_dp;
  BackPanelSpring arrow_h_dp;
  BackPanelSpring arrow_alpha;

  void Reset() {
    initialized = false;
  }
  void Step(const BackPanelState& state, float scale, float dt_sec);
};

class BackPanel {
 public:
  // Draws the Android 17 AOSP SystemUI BackPanel indicator (using spring animator if provided).
  static void Draw(Canvas& canvas, const Theme& theme, const BackPanelState& state,
                   const BackPanelAnimator* anim = nullptr);

  // Composites Android 17 Predictive Back: scales & rounds the current page (1.0 -> 0.90, 28dp
  // corners) revealing |underlying| with subtle parallax & scrim, then draws BackPanel on top.
  static void CompositePredictiveBack(const GRSurface* underlying, const GRSurface* current,
                                      const BackPanelState& state, const Theme& theme,
                                      const BackPanelAnimator* anim = nullptr);
};

}  // namespace recovery_ui::ui
