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

// Glif Expressive confirmation screen before flashing a local update package.
class InstallConfirmPage {
 public:
  static bool ShouldUseInstallConfirmPage(const std::vector<std::string>& headers,
                                          const std::vector<std::string>& items);

  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const std::vector<std::string>& headers,
                   const std::vector<std::string>& items, int selection, bool show_back,
                   MenuPageLayout* out_layout);
};

}  // namespace recovery_ui::ui
