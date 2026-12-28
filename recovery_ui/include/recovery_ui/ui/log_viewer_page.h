/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <string>
#include <vector>

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"
#include "recovery_ui/ui/virtual_keyboard.h"

namespace recovery_ui::ui {

struct LogViewerState {
  std::string title;
  std::vector<std::string> lines;
  std::string query;
  bool keyboard_open = false;
  int top_visual_line = 0;
  int active_match = 0;  // 0-based index into computed matches.
};

struct LogViewerLayout {
  Rect back_bounds;
  Rect search_bar_bounds;
  Rect clear_query_bounds;
  Rect prev_match_bounds;
  Rect next_match_bounds;
  Rect page_up_bounds;
  Rect page_down_bounds;
  Rect content_bounds;
  int visible_rows = 24;
  int total_visual_lines = 0;
  int max_top_line = 0;
  int match_count = 0;
  std::vector<int> match_visual_lines;  // Visual line index for each match.
};

class LogViewerPage {
 public:
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const LogViewerState& state, VirtualKeyboard& keyboard,
                   LogViewerLayout* out_layout);
};

}  // namespace recovery_ui::ui
