/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace recovery_ui::text {

enum class Typeface {
  kGoogleSansFlex,
  kOutfit,
  kJetBrainsMono,
};

enum class Weight {
  kRegular,
  kMedium,
  kBold,
};

enum class Icon {
  kBack,
  kChevron,
  kAndroid,
  kChip,
  kRefresh,
  kSettings,
  kTerminal,
  kStorage,
  kWarning,
  kInstall,
  kTrash,
  kPower,
  kBatteryEmpty,
  kBattery1,
  kBattery2,
  kBattery3,
  kBattery4,
  kBattery5,
  kBattery6,
  kBatteryFull,
  kBatteryCharging20,
  kBatteryCharging30,
  kBatteryCharging50,
  kBatteryCharging60,
  kBatteryCharging80,
  kBatteryChargingFull,
  kFolderZip,
  kFolder,
  kSchedule,
  kDescription,
};

enum class IconVariant {
  kOutlined,
  kFilled,
};

struct Bitmap {
  int width;
  int height;
  std::vector<uint8_t> alpha;
};

// Pixel size is relative to the font's 96-pixel generation size.
int Measure(std::string_view text, int pixel_size, Typeface typeface,
            Weight weight = Weight::kRegular);
int LineHeight(int pixel_size, Typeface typeface,
               Weight weight = Weight::kRegular);
Bitmap Rasterize(std::string_view text, int pixel_size, Typeface typeface,
                 Weight weight = Weight::kRegular);
Bitmap RasterizeIcon(Icon icon, int pixel_size,
                     IconVariant variant = IconVariant::kOutlined);

}  // namespace recovery_ui::text
