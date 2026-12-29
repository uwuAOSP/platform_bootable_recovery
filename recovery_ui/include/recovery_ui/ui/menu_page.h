/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

struct MenuHitItem {
  Rect bounds;
  int index = -1;
};

struct MenuPageLayout {
  Rect back_bounds;
  std::vector<MenuHitItem> items;
  size_t max_visible_items = 0;
  int collapse_range_px = 0;
  int max_scroll_px = 0;
  Rect scroll_viewport;
};

struct MenuToggleState {
  float system_mounted = 0.0f;  // 0.0 = off, 1.0 = on
  float adb_enabled = 0.0f;     // 0.0 = off, 1.0 = on
};

class MenuPage {
 public:
  // Draws a Material 3 Expressive grouped-preference menu screen with SettingsLib/Spa
  // collapsing LargeTopAppBar and pixel-smooth vertical scrolling.
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const std::vector<std::string>& headers, const std::vector<std::string>& items,
                   size_t first_visible, int selection, bool show_back,
                   MenuPageLayout* out_layout, const MenuToggleState* toggle_state = nullptr,
                   float scroll_offset_px = 0.0f, Rect pane_bounds = Rect{});
};

}  // namespace recovery_ui::ui
