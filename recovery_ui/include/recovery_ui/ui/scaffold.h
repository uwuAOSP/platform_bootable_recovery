/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

struct BatteryStatus {
  int percent = -1;
  bool charging = false;
  bool valid = false;
};

BatteryStatus ReadBatteryStatus();

class Scaffold {
 public:
  // Draws top bar (optional back button + battery pill). Returns bottom Y of the top bar.
  // When |left_origin_x| > 0 (two-pane detail view), the back button anchors inside the right pane.
  static int DrawTopBar(Canvas& canvas, const Theme& theme, int margin_x, int margin_top,
                        bool show_back, bool back_focused, Rect* out_back_bounds = nullptr,
                        int left_origin_x = 0);
};

}  // namespace recovery_ui::ui
