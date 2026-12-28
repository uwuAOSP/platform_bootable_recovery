/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <string>
#include <vector>

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/menu_page.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

enum class ProgressKind {
  kInstalling,
  kErasing,
  kError,
  kIdle,
};

struct ProgressState {
  ProgressKind kind = ProgressKind::kInstalling;
  bool determinate = false;
  float fraction = 0.0f;  // [0.0, 1.0] when determinate is true.
  float anim_time_sec = 0.0f;
  int stage = -1;
  int max_stage = -1;
  std::vector<std::string> log_lines;
};

// Google Glif Expressive progress & ADB Sideload screens.
class ProgressPage {
 public:
  static bool ShouldUseSideloadWaitingPage(const std::vector<std::string>& headers,
                                           const std::vector<std::string>& items);

  // Renders the Glif ADB Sideload / Rescue waiting screen (menu-backed with "Cancel").
  static void DrawSideloadWaiting(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                                  const std::vector<std::string>& headers,
                                  const std::vector<std::string>& items, int selection,
                                  const std::vector<std::string>& log_lines,
                                  MenuPageLayout* out_layout, float anim_time_sec = 0.0f);

  // Renders the Glif active installation / erasing progress screen with live logs.
  static void DrawProgress(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                           const ProgressState& state);
};

}  // namespace recovery_ui::ui
