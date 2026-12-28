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

class WarningPage {
 public:
  // Returns true if the given menu headers/items represent a boot-failure or destructive
  // confirmation warning screen that should use WarningPage instead of MenuPage.
  static bool ShouldUseWarningPage(const std::vector<std::string>& headers,
                                   const std::vector<std::string>& items);

  // Draws a Material 3 Expressive Recovery warning/confirmation screen and fills out_layout
  // with hit-test regions for Back and each action button.
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const std::vector<std::string>& headers, const std::vector<std::string>& items,
                   int selection, bool show_back, MenuPageLayout* out_layout);
};

}  // namespace recovery_ui::ui
