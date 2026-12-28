/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/fastbootd_page.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "recovery_ui/ui/scaffold.h"

namespace recovery_ui::ui {
namespace {

struct ActionIcon {
  text::Icon icon;
  Color color;
};

bool ContainsCI(std::string_view haystack, std::string_view needle) {
  if (needle.empty() || haystack.size() < needle.size()) return false;
  auto lower = [](unsigned char c) -> char {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
  };
  for (size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
    bool match = true;
    for (size_t j = 0; j < needle.size(); ++j) {
      if (lower(static_cast<unsigned char>(haystack[i + j])) !=
          lower(static_cast<unsigned char>(needle[j]))) {
        match = false;
        break;
      }
    }
    if (match) return true;
  }
  return false;
}

ActionIcon IconForFastbootAction(std::string_view label, const Theme& theme) {
  if (label == "System" || ContainsCI(label, "Reboot system")) {
    return {text::Icon::kAndroid, theme.positive};
  }
  if (label == "Bootloader" || ContainsCI(label, "bootloader")) {
    return {text::Icon::kChip, theme.text_primary};
  }
  if (label == "Recovery" || ContainsCI(label, "recovery")) {
    return {text::Icon::kRefresh, theme.text_primary};
  }
  return {text::Icon::kPower, theme.text_primary};
}

bool IsPowerOff(std::string_view label) {
  return ContainsCI(label, "Power off");
}

void DrawFastbootActionRow(Canvas& canvas, const Theme& theme, Rect bounds, CornerRadii radii,
                           std::string_view label, bool focused) {
  canvas.FillRoundedRect(bounds, radii, theme.surface);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const ActionIcon ai = IconForFastbootAction(label, theme);
  const int pad_x = canvas.Dp(18);
  const int icon_px = canvas.Dp(22);
  const Rect icon_box{bounds.x + pad_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
  canvas.DrawIconCentered(ai.icon, icon_box, icon_px, ai.color);

  const int text_x = icon_box.Right() + canvas.Dp(14);
  canvas.DrawTextCenteredY(label, text_x, bounds.y, bounds.h, canvas.Dp(15),
                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                           theme.text_primary);
}

}  // namespace

void FastbootdPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                         const std::vector<std::string>& device_info_lines,
                         const std::vector<std::string>& items, int selection,
                         MenuPageLayout* out_layout) {
  if (out_layout) {
    out_layout->back_bounds = Rect{};
    out_layout->items.clear();
    out_layout->max_visible_items = items.size();
  }

  canvas.Clear(theme.bg);

  const int top_bar_bottom =
      Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, /*show_back=*/false,
                           /*back_focused=*/false);

  const int pad_x = std::max(margin_x, canvas.Dp(20));
  const int usable_w = canvas.Width() - 2 * pad_x;

  // Brand title: "uwuAOSP" (uwuCLI 3-stop gradient) + "fastbootD" (pure white).
  int y = top_bar_bottom + canvas.Dp(34);
  const int title_px = canvas.Dp(26);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int brand_w =
      canvas.MeasureText("uwuAOSP", title_px, text::Typeface::kOutfit, text::Weight::kBold);
  canvas.DrawTextGradientCenteredY("uwuAOSP", pad_x, y, title_h, title_px, text::Typeface::kOutfit,
                                   text::Weight::kBold, theme.brand_gradient_start,
                                   theme.brand_gradient_mid, theme.brand_gradient_end);
  canvas.DrawTextCenteredY("fastbootD", pad_x + brand_w + canvas.Dp(7), y, title_h, title_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.brand_title_white);
  y += title_h + canvas.Dp(24);

  // Status card: "Ready for operation" (+ subtle device info line if available).
  const int status_h = canvas.Dp(132);
  const Rect status_rect{pad_x, y, usable_w, status_h};
  canvas.FillRoundedRect(status_rect, CornerRadii::Uniform(canvas.Dp(20)), theme.surface);

  const std::string status_text = "Ready for operation";
  const int status_px = canvas.Dp(15);
  const int status_w = canvas.MeasureText(status_text, status_px, text::Typeface::kGoogleSansFlex,
                                          text::Weight::kRegular);
  const int status_x = status_rect.x + (status_rect.w - status_w) / 2;

  std::string subtitle;
  if (!device_info_lines.empty()) {
    // Show first device info line (e.g. "Product name - astonc") subtly underneath.
    subtitle = device_info_lines[0];
  }

  if (subtitle.empty()) {
    canvas.DrawTextCenteredY(status_text, status_x, status_rect.y, status_rect.h, status_px,
                             text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                             theme.text_primary);
  } else {
    const int sub_px = canvas.Dp(11);
    const int status_lh = canvas.TextLineHeight(status_px, text::Typeface::kGoogleSansFlex,
                                                text::Weight::kRegular);
    const int sub_lh =
        canvas.TextLineHeight(sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
    const int gap = canvas.Dp(8);
    const int block_y = status_rect.y + (status_rect.h - (status_lh + gap + sub_lh)) / 2;
    const int sub_w = canvas.MeasureText(subtitle, sub_px, text::Typeface::kGoogleSansFlex,
                                         text::Weight::kRegular);
    canvas.DrawText(status_text, status_x, block_y, status_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kRegular, theme.text_primary);
    canvas.DrawText(subtitle, status_rect.x + (status_rect.w - sub_w) / 2,
                    block_y + status_lh + gap, sub_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kRegular, theme.text_secondary);
  }
  y = status_rect.Bottom() + canvas.Dp(26);

  // "Reboot to..." section label.
  const int sec_px = canvas.Dp(14);
  const int sec_h =
      canvas.TextLineHeight(sec_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  canvas.DrawText("Reboot to...", pad_x, y, sec_px, text::Typeface::kGoogleSansFlex,
                  text::Weight::kRegular, theme.text_secondary);
  y += sec_h + canvas.Dp(12);

  // Grouped action list (System / Bootloader / Recovery + isolated Power off).
  const int row_h = canvas.Dp(54);
  const int group_gap = canvas.Dp(3);
  const int isolated_gap = canvas.Dp(14);
  const int outer_r = canvas.Dp(18);
  const int inner_r = canvas.Dp(4);

  for (size_t i = 0; i < items.size(); ++i) {
    const bool isolated = (items.size() >= 2 && IsPowerOff(items[i]));
    if (i > 0) {
      const bool prev_isolated = (items.size() >= 2 && IsPowerOff(items[i - 1]));
      y += (isolated || prev_isolated) ? isolated_gap : group_gap;
    }

    const bool first_in_group = isolated || i == 0 || (items.size() >= 2 && IsPowerOff(items[i - 1]));
    const bool last_in_group =
        isolated || (i + 1 == items.size()) || (items.size() >= 2 && IsPowerOff(items[i + 1]));

    const Rect row_rect{pad_x, y, usable_w, row_h};
    const CornerRadii radii = CornerRadii::Grouped(first_in_group, last_in_group, outer_r, inner_r);
    DrawFastbootActionRow(canvas, theme, row_rect, radii, items[i],
                          static_cast<int>(i) == selection);
    if (out_layout) {
      out_layout->items.push_back(MenuHitItem{row_rect, static_cast<int>(i)});
    }
    y += row_h;
  }
}

}  // namespace recovery_ui::ui
