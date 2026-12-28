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

class FastbootdPage {
 public:
  // Draws the redesigned uwuAOSP fastbootD screen and outputs hit-test regions for its actions.
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const std::vector<std::string>& device_info_lines,
                   const std::vector<std::string>& items, int selection,
                   MenuPageLayout* out_layout);
};

}  // namespace recovery_ui::ui
