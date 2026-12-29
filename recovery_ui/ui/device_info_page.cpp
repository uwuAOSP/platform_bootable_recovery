/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/device_info_page.h"

#include <dirent.h>
#include <sys/utsname.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <string_view>

#ifdef __ANDROID__
#include <android-base/file.h>
#include <android-base/parseint.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <cutils/properties.h>
#endif

#include "recovery_ui/ui/scaffold.h"
#include "recovery_ui/ui/widgets.h"

namespace recovery_ui::ui {
namespace {

Color LerpColor(Color a, Color b, float t) {
  const float u = std::clamp(t, 0.0f, 1.0f);
  auto ch = [u](uint8_t x, uint8_t y) -> uint8_t {
    return static_cast<uint8_t>(std::clamp(std::lround(x + (y - x) * u), 0L, 255L));
  };
  return Color{ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), ch(a.a, b.a)};
}

std::string EllipsizeText(const Canvas& canvas, std::string_view text, int max_w, int px,
                          text::Typeface typeface, text::Weight weight) {
  if (max_w <= 0) return "";
  if (canvas.MeasureText(text, px, typeface, weight) <= max_w) {
    return std::string(text);
  }
  constexpr std::string_view kEllipsis = "...";
  const int ellipsis_w = canvas.MeasureText(kEllipsis, px, typeface, weight);
  if (ellipsis_w >= max_w) return "...";

  size_t lo = 0;
  size_t hi = text.size();
  while (lo < hi) {
    const size_t mid = (lo + hi + 1) / 2;
    if (canvas.MeasureText(text.substr(0, mid), px, typeface, weight) + ellipsis_w <= max_w) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  return std::string(text.substr(0, lo)) + "...";
}

#ifdef __ANDROID__
std::string GetFirstProp(std::initializer_list<const char*> keys, const std::string& fallback) {
  for (const char* k : keys) {
    std::string v = android::base::GetProperty(k, "");
    if (!v.empty()) return v;
  }
  return fallback;
}

std::string ReadMemTotal() {
  std::ifstream in("/proc/meminfo");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("MemTotal:", 0) == 0) {
      unsigned long long kb = 0;
      if (std::sscanf(line.c_str(), "MemTotal: %llu", &kb) == 1 && kb > 0) {
        double gb = static_cast<double>(kb) / (1024.0 * 1024.0);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1f GB", gb);
        return buf;
      }
      break;
    }
  }
  return "Unknown";
}

std::string ReadBatteryDetails() {
  DIR* dir = opendir("/sys/class/power_supply");
  if (!dir) return "Unavailable";
  std::string result = "Unavailable";
  while (dirent* de = readdir(dir)) {
    if (de->d_name[0] == '.') continue;
    const std::string base = std::string("/sys/class/power_supply/") + de->d_name;
    std::string type;
    if (!android::base::ReadFileToString(base + "/type", &type)) continue;
    if (android::base::Trim(type) != "Battery") continue;

    std::string cap_s, status_s, temp_s, volt_s;
    android::base::ReadFileToString(base + "/capacity", &cap_s);
    android::base::ReadFileToString(base + "/status", &status_s);
    android::base::ReadFileToString(base + "/temp", &temp_s);
    android::base::ReadFileToString(base + "/voltage_now", &volt_s);

    cap_s = android::base::Trim(cap_s);
    status_s = android::base::Trim(status_s);
    std::string out = cap_s.empty() ? "--%" : (cap_s + "%");
    if (!status_s.empty()) out += " (" + status_s + ")";

    int temp_tenth = 0;
    if (android::base::ParseInt(android::base::Trim(temp_s), &temp_tenth)) {
      char tbuf[32];
      std::snprintf(tbuf, sizeof(tbuf), " | %.1f C", static_cast<double>(temp_tenth) / 10.0);
      out += tbuf;
    }
    long long uv = 0;
    if (android::base::ParseInt(android::base::Trim(volt_s), &uv) && uv > 0) {
      char vbuf[32];
      std::snprintf(vbuf, sizeof(vbuf), " | %.2f V", static_cast<double>(uv) / 1000000.0);
      out += vbuf;
    }
    result = out;
    break;
  }
  closedir(dir);
  return result;
}
#endif

}  // namespace

DeviceInfoSummary DeviceInfoPage::CollectSummary() {
#ifdef __ANDROID__
  const std::string model = GetFirstProp(
      {"ro.product.model", "ro.product.odm.model", "ro.product.system.model"}, "Android Device");
  const std::string device =
      GetFirstProp({"ro.product.device", "ro.build.product", "ro.product.odm.device"}, "unknown");
  const std::string slot = android::base::GetProperty("ro.boot.slot_suffix", "");
  const std::string release =
      GetFirstProp({"ro.uwuaosp.version", "ro.build.version.release"}, "17");

  DeviceInfoSummary s;
  s.headline = (model.find(device) != std::string::npos) ? model : (model + " (" + device + ")");
  s.subtitle = (!slot.empty() ? ("Slot " + slot + "  |  ") : std::string("")) +
               "uwuAOSP " + release;
  return s;
#else
  return DeviceInfoSummary{
      .headline = "OnePlus Ace 3 (astonc)",
      .subtitle = "Slot _a  |  uwuAOSP 17.0",
  };
#endif
}

DeviceInfoData DeviceInfoPage::Collect(int screen_w, int screen_h) {
  DeviceInfoData data;
  data.summary = CollectSummary();

#ifdef __ANDROID__
  struct utsname u {};
  uname(&u);
  const std::string model = GetFirstProp(
      {"ro.product.model", "ro.product.odm.model", "ro.product.system.model"}, "Unknown");
  const std::string device =
      GetFirstProp({"ro.product.device", "ro.build.product", "ro.product.odm.device"}, "Unknown");
  const std::string manufacturer =
      GetFirstProp({"ro.product.manufacturer", "ro.product.odm.manufacturer"}, "Unknown");
  const std::string hardware =
      GetFirstProp({"ro.board.platform", "ro.hardware", "ro.boot.hardware"}, "Unknown");
  const std::string arch = (u.machine[0] != '\0') ? std::string(u.machine) : "aarch64";
  const std::string mem_total = ReadMemTotal();

  const std::string slot = android::base::GetProperty("ro.boot.slot_suffix", "");
  const std::string slot_label = slot.empty() ? "Non-A/B" : ("Slot " + slot);
  const std::string build_id =
      GetFirstProp({"ro.build.display.id", "ro.uwuaosp.version", "ro.build.version.release"},
                   "uwuAOSP");
  const std::string kernel = (u.release[0] != '\0') ? std::string(u.release) : "Unknown";
  const std::string patch =
      GetFirstProp({"ro.build.version.security_patch"}, "Unknown");
  const std::string serial =
      GetFirstProp({"ro.serialno", "ro.boot.serialno"}, "Unknown");

  const std::string battery = ReadBatteryDetails();
  const std::string bootloader = GetFirstProp({"ro.boot.bootloader"}, "Unknown");
  const std::string vboot = GetFirstProp({"ro.boot.verifiedbootstate"}, "unknown");
  const std::string display = std::to_string(screen_w) + " x " + std::to_string(screen_h);

  data.sections = {
      DeviceInfoSection{
          .title = "Device",
          .fields =
              {
                  {"Model", model, false},
                  {"Codename", device, false},
                  {"Manufacturer", manufacturer, false},
                  {"Hardware / SoC", hardware, false},
                  {"Architecture", arch, false},
                  {"Memory", mem_total, false},
              },
      },
      DeviceInfoSection{
          .title = "System & slot",
          .fields =
              {
                  {"Active slot", slot_label, !slot.empty()},
                  {"Build", build_id, false},
                  {"Kernel", kernel, false},
                  {"Security patch", patch, false},
                  {"Serial number", serial, false},
              },
      },
      DeviceInfoSection{
          .title = "Status",
          .fields =
              {
                  {"Battery", battery, false},
                  {"Bootloader", bootloader, false},
                  {"Verified boot", vboot, false},
                  {"Display", display, false},
              },
      },
  };
#else
  const std::string display = std::to_string(screen_w) + " x " + std::to_string(screen_h);
  data.sections = {
      DeviceInfoSection{
          .title = "Device",
          .fields =
              {
                  {"Model", "OnePlus Ace 3", false},
                  {"Codename", "astonc", false},
                  {"Manufacturer", "OnePlus", false},
                  {"Hardware / SoC", "kalama (Snapdragon 8 Gen 2)", false},
                  {"Architecture", "aarch64", false},
                  {"Memory", "16.0 GB", false},
              },
      },
      DeviceInfoSection{
          .title = "System & slot",
          .fields =
              {
                  {"Active slot", "Slot _a", true},
                  {"Build", "uwuAOSP 17.0-20261228-astonc", false},
                  {"Kernel", "6.12.0-uwuAOSP #1 SMP PREEMPT", false},
                  {"Security patch", "2026-12-05", false},
                  {"Serial number", "8f3c29a1", false},
              },
      },
      DeviceInfoSection{
          .title = "Status",
          .fields =
              {
                  {"Battery", "82% (Discharging) | 31.4 C | 4.18 V", false},
                  {"Bootloader", "PJE110_15.0.0.820", false},
                  {"Verified boot", "orange (unlocked)", false},
                  {"Display", display, false},
              },
      },
  };
#endif

  return data;
}

std::vector<std::string> DeviceInfoPage::CollectAllProperties() {
  std::vector<std::string> props;
#ifdef __ANDROID__
  property_list(
      [](const char* key, const char* value, void* cookie) {
        auto* out = static_cast<std::vector<std::string>*>(cookie);
        out->push_back(std::string(key ? key : "") + " = " + (value ? value : ""));
      },
      &props);
  std::sort(props.begin(), props.end());
#else
  props = {
      "ro.board.platform = kalama",
      "ro.boot.bootloader = PJE110_15.0.0.820",
      "ro.boot.dynamic_partitions = true",
      "ro.boot.hardware = qcom",
      "ro.boot.serialno = 8f3c29a1",
      "ro.boot.slot_suffix = _a",
      "ro.boot.verifiedbootstate = orange",
      "ro.build.display.id = uwuAOSP_astonc-user 17 CP2A.260605.016",
      "ro.build.fingerprint = OnePlus/PJE110/OP594DL1:17/CP2A.260605.016:user/release-keys",
      "ro.build.product = astonc",
      "ro.build.type = user",
      "ro.build.version.release = 17",
      "ro.build.version.security_patch = 2026-12-05",
      "ro.crypto.state = encrypted",
      "ro.hardware = qcom",
      "ro.product.brand = OnePlus",
      "ro.product.device = astonc",
      "ro.product.manufacturer = OnePlus",
      "ro.product.model = OnePlus Ace 3",
      "ro.recovery.usb.vid = 22d9",
      "ro.serialno = 8f3c29a1",
      "ro.uwuaosp.version = 17.0.205",
      "sys.usb.config = adb",
      "sys.usb.controller = a600000.dwc3",
  };
#endif
  return props;
}

void DeviceInfoPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                          const DeviceInfoData& data, float scroll_offset_px,
                          MenuPageLayout* out_layout, Rect pane_bounds) {
  if (out_layout) {
    out_layout->back_bounds = Rect{};
    out_layout->items.clear();
    out_layout->max_visible_items = 0;
    out_layout->collapse_range_px = 0;
    out_layout->max_scroll_px = 0;
    out_layout->scroll_viewport = Rect{};
  }

  const Rect pane = pane_bounds.Empty() ? Rect{0, 0, canvas.Width(), canvas.Height()} : pane_bounds;
  if (pane_bounds.Empty()) {
    canvas.Clear(theme.bg);
  } else {
    canvas.FillRect(pane, theme.bg);
  }

  const int top_y = canvas.IsLandscape()
                        ? std::max(margin_y + canvas.Dp(12), canvas.Dp(20))
                        : std::max(margin_y + canvas.Dp(18), canvas.Dp(38));
  const int bar_h = canvas.Dp(36);
  const int top_bar_bottom = top_y + bar_h;
  const int pinned_bottom = top_bar_bottom + canvas.Dp(10);
  const int bottom_safe_pad = std::max(margin_y, canvas.Dp(24));

  const Rect content_frame = canvas.ContentFrameIn(pane, margin_x, 620.0f, 16.0f);
  const int pad_x = content_frame.x;
  const int usable_w = content_frame.w;

  constexpr std::string_view kTitle = "About device";
  const int title_px = canvas.Dp(26);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
  const int expanded_title_y = top_bar_bottom + canvas.Dp(26);
  const int content_base_y = expanded_title_y + title_h + canvas.Dp(16);
  const int collapse_range_px = std::max(1, content_base_y - (pinned_bottom + canvas.Dp(8)));

  // SettingsLib/Spa Expressive metrics.
  const int row_h = canvas.Dp(62);
  const int group_gap = canvas.Dp(2);        // SettingsSpace.extraSmall1
  const int section_gap = canvas.Dp(20);     // SettingsSpace.small3
  const int section_px = canvas.Dp(14);      // labelLargeEmphasized
  const int section_h =
      canvas.TextLineHeight(section_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int section_label_gap = canvas.Dp(8);  // SettingsSpace.extraSmall4
  const int outer_r = canvas.Dp(20);           // SettingsRadius.large2
  const int inner_r = canvas.Dp(4);            // SettingsRadius.extraSmall2

  struct LaidOutRow {
    int y = 0;
    int h = 0;
    bool first = false;
    bool last = false;
    const DeviceInfoField* field = nullptr;
  };
  struct LaidOutHeader {
    int y = 0;
    std::string_view title;
  };

  std::vector<LaidOutHeader> headers;
  std::vector<LaidOutRow> rows;
  int doc_y = content_base_y;
  for (size_t s = 0; s < data.sections.size(); ++s) {
    const auto& sec = data.sections[s];
    if (sec.fields.empty()) continue;
    if (s > 0) doc_y += section_gap;
    headers.push_back(LaidOutHeader{doc_y, sec.title});
    doc_y += section_h + section_label_gap;
    for (size_t i = 0; i < sec.fields.size(); ++i) {
      if (i > 0) doc_y += group_gap;
      rows.push_back(LaidOutRow{
          .y = doc_y,
          .h = row_h,
          .first = (i == 0),
          .last = (i + 1 == sec.fields.size()),
          .field = &sec.fields[i],
      });
      doc_y += row_h;
    }
  }

  // Interactive bottom card: "System properties" -> searchable properties page.
  doc_y += section_gap;
  const int props_header_y = doc_y;
  headers.push_back(LaidOutHeader{props_header_y, "Properties"});
  doc_y += section_h + section_label_gap;
  const int props_card_y = doc_y;
  const int props_card_h = canvas.Dp(66);
  doc_y += props_card_h;

  const int total_doc_bottom = doc_y + bottom_safe_pad;
  const int content_max_scroll = std::max(0, total_doc_bottom - canvas.Height());
  const int max_scroll_px = std::max(collapse_range_px, content_max_scroll);
  const float scroll = std::clamp(scroll_offset_px, 0.0f, static_cast<float>(max_scroll_px));
  const int scroll_i = static_cast<int>(std::lround(scroll));
  const float collapse_t = std::clamp(scroll / static_cast<float>(collapse_range_px), 0.0f, 1.0f);

  const Rect viewport{pane.x, pinned_bottom, pane.w, std::max(1, pane.Bottom() - pinned_bottom)};
  if (out_layout) {
    out_layout->collapse_range_px = collapse_range_px;
    out_layout->max_scroll_px = max_scroll_px;
    out_layout->scroll_viewport = viewport;
  }

  // 1. Scrollable content clipped below pinned TopAppBar.
  canvas.PushClip(viewport);

  const float expanded_alpha = 1.0f - std::clamp(collapse_t / 0.65f, 0.0f, 1.0f);
  if (expanded_alpha > 0.01f) {
    const int ty = expanded_title_y - static_cast<int>(std::lround(scroll * 0.85f));
    Color tcol = theme.brand_title_white;
    tcol.a = static_cast<uint8_t>(std::lround(expanded_alpha * 255.0f));
    canvas.DrawText(kTitle, pad_x, ty, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, tcol);
  }

  for (const auto& h : headers) {
    const int hy = h.y - scroll_i;
    if (hy + section_h < pinned_bottom || hy > canvas.Height()) continue;
    canvas.DrawText(h.title, pad_x + canvas.Dp(8), hy, section_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kBold, theme.primary);
  }

  const int card_pad_x = canvas.Dp(16);
  const int label_px = canvas.Dp(15);
  const int value_px = canvas.Dp(13);
  const int label_h =
      canvas.TextLineHeight(label_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
  const int value_h =
      canvas.TextLineHeight(value_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  const int line_gap = canvas.Dp(3);
  const int text_block_h = label_h + line_gap + value_h;

  for (const auto& r : rows) {
    const int ry = r.y - scroll_i;
    if (ry + r.h < pinned_bottom || ry > canvas.Height()) continue;
    const Rect card{pad_x, ry, usable_w, r.h};
    const CornerRadii radii = CornerRadii::Grouped(r.first, r.last, outer_r, inner_r);
    canvas.FillRoundedRect(card, radii, theme.surface);

    const int max_w = usable_w - 2 * card_pad_x;
    const int top_text_y = ry + (r.h - text_block_h) / 2;
    const std::string fitted_label = EllipsizeText(
        canvas, r.field->label, max_w, label_px, text::Typeface::kGoogleSansFlex,
        text::Weight::kMedium);
    const std::string fitted_value = EllipsizeText(
        canvas, r.field->value, max_w, value_px, text::Typeface::kGoogleSansFlex,
        text::Weight::kRegular);

    canvas.DrawText(fitted_label, pad_x + card_pad_x, top_text_y, label_px,
                    text::Typeface::kGoogleSansFlex, text::Weight::kMedium, theme.text_primary);
    canvas.DrawText(fitted_value, pad_x + card_pad_x, top_text_y + label_h + line_gap, value_px,
                    text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                    r.field->accent_value ? theme.primary : theme.text_secondary);
  }

  // Draw the bottom "System properties" navigation preference card.
  const int py = props_card_y - scroll_i;
  if (py + props_card_h >= pinned_bottom && py <= canvas.Height()) {
    const Rect pcard{pad_x, py, usable_w, props_card_h};
    canvas.FillRoundedRect(pcard, CornerRadii::Uniform(outer_r), theme.surface);
    const int chev_d = canvas.Dp(24);
    const int chev_cx = pcard.Right() - card_pad_x - chev_d / 2;
    const int max_pw = (chev_cx - chev_d / 2) - (pad_x + card_pad_x) - canvas.Dp(10);
    const int ptext_y = py + (props_card_h - text_block_h) / 2;
    canvas.DrawText(EllipsizeText(canvas, "System properties", max_pw, label_px,
                                  text::Typeface::kGoogleSansFlex, text::Weight::kMedium),
                    pad_x + card_pad_x, ptext_y, label_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, theme.text_primary);
    canvas.DrawText(EllipsizeText(canvas, "View and search all system properties", max_pw, value_px,
                                  text::Typeface::kGoogleSansFlex, text::Weight::kRegular),
                    pad_x + card_pad_x, ptext_y + label_h + line_gap, value_px,
                    text::Typeface::kGoogleSansFlex, text::Weight::kRegular, theme.text_secondary);
    DrawChevronBadge(canvas, theme, chev_cx, py + props_card_h / 2, chev_d);
    if (out_layout) {
      const Rect hit = pcard.Intersect(viewport);
      if (!hit.Empty()) {
        out_layout->items.push_back(MenuHitItem{hit, kPropsItemIndex});
      }
    }
  }

  // Right-edge scrollbar when content overflows.
  if (content_max_scroll > canvas.Dp(12)) {
    const int sb_w = std::max(2, canvas.Dp(3));
    const int sb_margin = canvas.Dp(4);
    const int track_top = pinned_bottom + canvas.Dp(8);
    const int track_h = std::max(canvas.Dp(24), canvas.Height() - track_top - bottom_safe_pad);
    const float visible_ratio =
        std::clamp(static_cast<float>(viewport.h) /
                       static_cast<float>(std::max(1, total_doc_bottom - pinned_bottom)),
                   0.12f, 0.9f);
    const int thumb_h =
        std::max(canvas.Dp(28), static_cast<int>(std::lround(track_h * visible_ratio)));
    const float scroll_frac = scroll / static_cast<float>(std::max(1, max_scroll_px));
    const int thumb_y =
        track_top + static_cast<int>(std::lround((track_h - thumb_h) * scroll_frac));
    canvas.FillRoundedRect(Rect{pane.Right() - sb_margin - sb_w, thumb_y, sb_w, thumb_h},
                           CornerRadii::Uniform(sb_w / 2), Color{255, 255, 255, 72});
  }

  canvas.PopClip();

  // 2. Pinned TopAppBar with scrolled container elevation and collapsed title.
  const float bar_tint_t = std::clamp((collapse_t - 0.55f) / 0.45f, 0.0f, 1.0f);
  const Color scrolled_bar_bg{27, 30, 34, 255};
  canvas.FillRect(Rect{pane.x, pane.y, pane.w, pinned_bottom},
                  LerpColor(theme.bg, scrolled_bar_bg, bar_tint_t));

  Rect back_bounds{};
  Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, /*show_back=*/true,
                       /*back_focused=*/false, &back_bounds, pane.x);
  if (out_layout) {
    out_layout->back_bounds = back_bounds;
  }

  const float collapsed_alpha = std::clamp((collapse_t - 0.40f) / 0.55f, 0.0f, 1.0f);
  if (collapsed_alpha > 0.01f) {
    const int small_px = canvas.Dp(18);
    const int small_x = back_bounds.Right() + canvas.Dp(12);
    const int settle_dy = static_cast<int>(std::lround((1.0f - collapsed_alpha) * canvas.Dp(5)));
    Color scol = theme.brand_title_white;
    scol.a = static_cast<uint8_t>(std::lround(collapsed_alpha * 255.0f));
    canvas.DrawTextCenteredY(kTitle, small_x, top_y + settle_dy, bar_h, small_px,
                             text::Typeface::kGoogleSansFlex, text::Weight::kMedium, scol);
  }
}

}  // namespace recovery_ui::ui
