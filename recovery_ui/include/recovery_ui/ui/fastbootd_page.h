/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/menu_page.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

enum class FastbootdOpState {
  kIdle,
  kDownloading,
  kFlashing,
  kErasing,
  kSuccess,
  kError,
};

struct FastbootdProgress {
  FastbootdOpState state = FastbootdOpState::kIdle;
  std::string headline;
  std::string detail;
  float fraction = 0.0f;
  float anim_time_sec = 0.0f;

  bool IsAnimating() const {
    return state == FastbootdOpState::kDownloading || state == FastbootdOpState::kFlashing ||
           state == FastbootdOpState::kErasing;
  }
};

class FastbootdPage {
 public:
  // Parses a /dev/kmsg line emitted by fastbootd ([FBD] ...) and updates |progress|.
  // Returns true if |progress| changed.
  static bool ParseKmsgLine(std::string_view line, FastbootdProgress* progress);

  // Draws the redesigned uwuAOSP fastbootD screen with live operation progress.
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const std::vector<std::string>& device_info_lines,
                   const std::vector<std::string>& items, int selection,
                   MenuPageLayout* out_layout, const FastbootdProgress* progress = nullptr);
};

}  // namespace recovery_ui::ui
