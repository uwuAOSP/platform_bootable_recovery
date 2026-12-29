/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <array>

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

class HomePage {
 public:
  static constexpr size_t kCardCount = 7;

  // Draws the redesigned Home screen and outputs hit-test bounds for each card:
  // [0]=Install or update, [1]=Terminal, [2]=Logs, [3]=Settings, [4]=Power, [5]=Reset,
  // [6]=Device info.
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y, int selection,
                   std::array<Rect, kCardCount>* out_card_bounds);

  // Draws the persistent 36.36% primary Home rail on the left pane of two-pane tablet layouts,
  // highlighting |active_index| to reflect the currently open detail page.
  static void DrawSidebar(Canvas& canvas, const Theme& theme, Rect pane, int margin_y,
                          int active_index, std::array<Rect, kCardCount>* out_card_bounds);
};

}  // namespace recovery_ui::ui
