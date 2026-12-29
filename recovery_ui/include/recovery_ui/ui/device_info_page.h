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

struct DeviceInfoSummary {
  std::string headline;
  std::string subtitle;
};

struct DeviceInfoField {
  std::string label;
  std::string value;
  bool accent_value = false;
};

struct DeviceInfoSection {
  std::string title;
  std::vector<DeviceInfoField> fields;
};

struct DeviceInfoData {
  DeviceInfoSummary summary;
  std::vector<DeviceInfoSection> sections;
};

class DeviceInfoPage {
 public:
  static constexpr int kPropsItemIndex = 0;

  // Collects live device/hardware/slot/battery info on Android (or representative mock info on host).
  static DeviceInfoData Collect(int screen_w, int screen_h);
  static DeviceInfoSummary CollectSummary();
  // Enumerates all system properties sorted alphabetically as "key = value".
  static std::vector<std::string> CollectAllProperties();

  // Draws the SettingsLib/Spa-styled scrollable Device info page with collapsing LargeTopAppBar.
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const DeviceInfoData& data, float scroll_offset_px,
                   MenuPageLayout* out_layout, Rect pane_bounds = Rect{});
};

}  // namespace recovery_ui::ui
