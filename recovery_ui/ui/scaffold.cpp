/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/scaffold.h"

#include <dirent.h>

#include <algorithm>
#include <string>

#include <android-base/file.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>

namespace recovery_ui::ui {
namespace {

bool ReadBatteryFromDir(const std::string& dir, BatteryStatus* out) {
  std::string type;
  if (!android::base::ReadFileToString(dir + "/type", &type)) return false;
  if (android::base::Trim(type) != "Battery") return false;

  std::string cap_str;
  if (!android::base::ReadFileToString(dir + "/capacity", &cap_str)) return false;
  int cap = 0;
  if (!android::base::ParseInt(android::base::Trim(cap_str), &cap)) return false;

  std::string status_str;
  bool charging = false;
  if (android::base::ReadFileToString(dir + "/status", &status_str)) {
    const std::string trimmed = android::base::Trim(status_str);
    charging = (trimmed == "Charging" || trimmed == "Full");
  }

  out->percent = std::clamp(cap, 0, 100);
  out->charging = charging;
  out->valid = true;
  return true;
}

text::Icon BatteryIconFor(const BatteryStatus& status) {
  if (!status.valid) return text::Icon::kBatteryFull;
  const int p = status.percent;
  if (status.charging) {
    if (p >= 95) return text::Icon::kBatteryChargingFull;
    if (p >= 75) return text::Icon::kBatteryCharging80;
    if (p >= 55) return text::Icon::kBatteryCharging60;
    if (p >= 45) return text::Icon::kBatteryCharging50;
    if (p >= 25) return text::Icon::kBatteryCharging30;
    return text::Icon::kBatteryCharging20;
  }
  if (p >= 95) return text::Icon::kBatteryFull;
  if (p >= 82) return text::Icon::kBattery6;
  if (p >= 68) return text::Icon::kBattery5;
  if (p >= 54) return text::Icon::kBattery4;
  if (p >= 40) return text::Icon::kBattery3;
  if (p >= 25) return text::Icon::kBattery2;
  if (p >= 10) return text::Icon::kBattery1;
  return text::Icon::kBatteryEmpty;
}

}  // namespace

BatteryStatus ReadBatteryStatus() {
  BatteryStatus status;
  if (ReadBatteryFromDir("/sys/class/power_supply/battery", &status)) {
    return status;
  }

  DIR* dir = opendir("/sys/class/power_supply");
  if (!dir) return status;
  while (dirent* entry = readdir(dir)) {
    if (entry->d_name[0] == '.') continue;
    if (ReadBatteryFromDir(std::string("/sys/class/power_supply/") + entry->d_name, &status)) {
      break;
    }
  }
  closedir(dir);
  return status;
}

int Scaffold::DrawTopBar(Canvas& canvas, const Theme& theme, int margin_x, int margin_top,
                         bool show_back, bool back_focused, Rect* out_back_bounds,
                         int left_origin_x) {
  const int pad_x = std::max(margin_x, canvas.Dp(canvas.IsTablet() ? 24 : 20));
  // Clear center display cutout / punch-hole camera on portrait phones; compact on tablets.
  const int top_y = canvas.IsLandscape()
                        ? std::max(margin_top + canvas.Dp(12), canvas.Dp(20))
                        : std::max(margin_top + canvas.Dp(18), canvas.Dp(38));
  const int bar_h = canvas.Dp(36);

  if (show_back) {
    const int back_x = (left_origin_x > 0) ? (left_origin_x + canvas.Dp(20)) : pad_x;
    const Rect back_rect{back_x, top_y, bar_h, bar_h};
    const CornerRadii circle = CornerRadii::Uniform(bar_h / 2);
    canvas.FillRoundedRect(back_rect, circle, theme.surface);
    if (back_focused) {
      canvas.StrokeRoundedRect(back_rect, circle, canvas.Dp(2), theme.focus_ring);
    }
    canvas.DrawIconCentered(text::Icon::kBack, back_rect, canvas.Dp(20), theme.text_primary);
    if (out_back_bounds) *out_back_bounds = back_rect;
  } else if (out_back_bounds) {
    *out_back_bounds = Rect{};
  }

  // Top-right battery status pill.
  const BatteryStatus battery = ReadBatteryStatus();
  const std::string label = battery.valid ? (std::to_string(battery.percent) + "%") : "--%";
  const int text_px = canvas.Dp(11);
  const int icon_px = canvas.Dp(16);
  const int text_w = canvas.MeasureText(label, text_px, text::Typeface::kGoogleSansFlex,
                                        text::Weight::kRegular);
  const int pill_h = canvas.Dp(24);
  const int pill_pad_x = canvas.Dp(10);
  const int inner_gap = canvas.Dp(4);
  const int pill_w = pill_pad_x * 2 + text_w + inner_gap + icon_px;
  const Rect pill_rect{canvas.Width() - pad_x - pill_w, top_y + (bar_h - pill_h) / 2, pill_w,
                       pill_h};

  canvas.FillRoundedRect(pill_rect, CornerRadii::Uniform(pill_h / 2), theme.surface);
  canvas.DrawTextCenteredY(label, pill_rect.x + pill_pad_x, pill_rect.y, pill_rect.h, text_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                           theme.text_secondary);
  const Rect icon_box{pill_rect.x + pill_pad_x + text_w + inner_gap, pill_rect.y, icon_px,
                      pill_rect.h};
  canvas.DrawIconCentered(BatteryIconFor(battery), icon_box, icon_px, theme.text_primary);

  return top_y + bar_h;
}

}  // namespace recovery_ui::ui
