/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/menu_page.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "recovery_ui/ui/scaffold.h"
#include "recovery_ui/ui/widgets.h"

namespace recovery_ui::ui {
namespace {

struct OptionalIcon {
  text::Icon icon;
  Color color;
};

bool ContainsCaseInsensitive(std::string_view haystack, std::string_view needle) {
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

std::optional<OptionalIcon> MatchKnownIcon(std::string_view label, const Theme& theme) {
  if (label == "System" || ContainsCaseInsensitive(label, "Reboot system")) {
    return OptionalIcon{text::Icon::kAndroid, theme.positive};
  }
  if (label == "FastbootD" || ContainsCaseInsensitive(label, "fastboot")) {
    return OptionalIcon{text::Icon::kWarning, theme.danger};
  }
  if (label == "Bootloader" || ContainsCaseInsensitive(label, "bootloader")) {
    return OptionalIcon{text::Icon::kChip, theme.text_primary};
  }
  if (label == "Recovery" || ContainsCaseInsensitive(label, "Reboot to recovery")) {
    return OptionalIcon{text::Icon::kRefresh, theme.text_primary};
  }
  if (label == "Rescue" || ContainsCaseInsensitive(label, "Enter rescue")) {
    return OptionalIcon{text::Icon::kSettings, theme.primary};
  }
  if (ContainsCaseInsensitive(label, "Power off")) {
    return OptionalIcon{text::Icon::kPower, theme.text_primary};
  }
  if (ContainsCaseInsensitive(label, "adb sideload") ||
      ContainsCaseInsensitive(label, "Apply from ADB")) {
    return OptionalIcon{text::Icon::kAndroid, theme.positive};
  }
  if (ContainsCaseInsensitive(label, "local storage") ||
      ContainsCaseInsensitive(label, "Choose from")) {
    return OptionalIcon{text::Icon::kStorage, theme.text_primary};
  }
  if (ContainsCaseInsensitive(label, "Format") || ContainsCaseInsensitive(label, "Factory data")) {
    return OptionalIcon{text::Icon::kTrash, theme.danger};
  }
  return std::nullopt;
}

bool IsDangerHeroItem(std::string_view label) {
  return label == "Factory reset" || ContainsCaseInsensitive(label, "Format data") ||
         ContainsCaseInsensitive(label, "Factory data reset");
}

bool IsIsolatedItem(std::string_view label) {
  return ContainsCaseInsensitive(label, "Power off") || label == "Cancel" ||
         IsDangerHeroItem(label);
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

std::vector<std::string> WrapText(const Canvas& canvas, std::string_view text, int max_w, int px,
                                  text::Typeface typeface, text::Weight weight, size_t max_lines) {
  std::vector<std::string> lines;
  if (text.empty() || max_w <= 0 || max_lines == 0) return lines;

  size_t pos = 0;
  while (pos < text.size() && lines.size() < max_lines) {
    while (pos < text.size() && text[pos] == ' ') ++pos;
    if (pos >= text.size()) break;

    if (lines.size() + 1 == max_lines) {
      lines.push_back(EllipsizeText(canvas, text.substr(pos), max_w, px, typeface, weight));
      break;
    }

    size_t best_end = pos;
    size_t scan = pos;
    while (scan < text.size()) {
      size_t next_space = text.find(' ', scan);
      if (next_space == std::string_view::npos) next_space = text.size();
      if (canvas.MeasureText(text.substr(pos, next_space - pos), px, typeface, weight) <= max_w) {
        best_end = next_space;
        scan = next_space + 1;
      } else {
        break;
      }
    }

    if (best_end == pos) {
      // Single long token without spaces: fit as many chars as possible.
      size_t lo = 1;
      size_t hi = text.size() - pos;
      while (lo < hi) {
        const size_t mid = (lo + hi + 1) / 2;
        if (canvas.MeasureText(text.substr(pos, mid), px, typeface, weight) <= max_w) {
          lo = mid;
        } else {
          hi = mid - 1;
        }
      }
      best_end = pos + lo;
    }
    lines.push_back(std::string(text.substr(pos, best_end - pos)));
    pos = best_end;
  }
  return lines;
}

void DrawDangerHeroCard(Canvas& canvas, const Theme& theme, Rect bounds, std::string_view label,
                        bool focused) {
  const CornerRadii radii = CornerRadii::Uniform(canvas.Dp(22));
  canvas.FillRoundedRect(bounds, radii, theme.tile_reset);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int pad_x = canvas.Dp(20);
  const int icon_px = canvas.Dp(26);
  const Rect icon_box{bounds.x + pad_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
  canvas.DrawIconCentered(text::Icon::kTrash, icon_box, icon_px, theme.danger);

  const int badge_d = canvas.Dp(26);
  const int badge_cx = bounds.Right() - pad_x - badge_d / 2;
  const int text_x = icon_box.Right() + canvas.Dp(14);
  const int max_text_w = (badge_cx - badge_d / 2) - text_x - canvas.Dp(10);

  const int title_px = canvas.Dp(17);
  const std::string fitted_title = EllipsizeText(
      canvas, label, max_text_w, title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);

  canvas.DrawTextCenteredY(fitted_title, text_x, bounds.y, bounds.h, title_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.text_primary);
  DrawChevronBadge(canvas, theme, badge_cx, bounds.y + bounds.h / 2, badge_d);
}

void DrawPreferenceCard(Canvas& canvas, const Theme& theme, Rect bounds, CornerRadii radii,
                        const std::optional<OptionalIcon>& icon, std::string_view label,
                        bool focused) {
  canvas.FillRoundedRect(bounds, radii, theme.surface);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int pad_x = canvas.Dp(18);
  int text_x = bounds.x + pad_x;
  if (icon.has_value()) {
    const int icon_px = canvas.Dp(22);
    const Rect icon_box{bounds.x + pad_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
    canvas.DrawIconCentered(icon->icon, icon_box, icon_px, icon->color);
    text_x = icon_box.Right() + canvas.Dp(14);
  }

  const int badge_d = canvas.Dp(24);
  const int badge_cx = bounds.Right() - canvas.Dp(14) - badge_d / 2;
  const int max_text_w = (badge_cx - badge_d / 2) - text_x - canvas.Dp(10);

  const int label_px = canvas.Dp(15);
  const std::string fitted = EllipsizeText(canvas, label, max_text_w, label_px,
                                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  canvas.DrawTextCenteredY(fitted, text_x, bounds.y, bounds.h, label_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                           theme.text_primary);
  DrawChevronBadge(canvas, theme, badge_cx, bounds.y + bounds.h / 2, badge_d);
}

struct SwitchItemSpec {
  text::Icon icon;
  Color container_color;
  Color icon_color;
  float progress = 0.0f;
};

std::optional<SwitchItemSpec> MatchSwitchItem(std::string_view label,
                                              const MenuToggleState* toggle_state) {
  if (label == "Mount system" || label == "Mount/unmount system") {
    return SwitchItemSpec{
        .icon = text::Icon::kStorage,
        .container_color = Color{0x28, 0x3B, 0x4A, 0xFF},  // secondaryContainer
        .icon_color = Color{0xC2, 0xE7, 0xFF, 0xFF},       // onSecondaryContainer
        .progress = toggle_state ? toggle_state->system_mounted : 0.0f,
    };
  }
  if (label == "Enable ADB" || label == "ADB") {
    return SwitchItemSpec{
        .icon = text::Icon::kAndroid,
        .container_color = Color{0x22, 0x35, 0x52, 0xFF},  // primaryContainer
        .icon_color = Color{0xD3, 0xE3, 0xFD, 0xFF},       // onPrimaryContainer
        .progress = toggle_state ? toggle_state->adb_enabled : 0.0f,
    };
  }
  return std::nullopt;
}

std::string_view SectionHeaderForItem(std::string_view menu_title, std::string_view label) {
  if (menu_title == "Advanced options") {
    if (label == "Mount system" || label == "Mount/unmount system" ||
        label == "Enable ADB" || label == "ADB") {
      return "System & debugging";
    }
    if (ContainsCaseInsensitive(label, "test")) {
      return "Diagnostics";
    }
  }
  return {};
}

void DrawSwitchPreferenceCard(Canvas& canvas, const Theme& theme, Rect bounds, CornerRadii radii,
                              const SwitchItemSpec& spec, std::string_view label, bool focused) {
  canvas.FillRoundedRect(bounds, radii, focused ? theme.surface_elevated : theme.surface);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int pad_x = canvas.Dp(16);
  const int badge_d = canvas.Dp(40);
  const Rect badge_box{bounds.x + pad_x, bounds.y + (bounds.h - badge_d) / 2, badge_d, badge_d};
  DrawTonalIconBadge(canvas, badge_box, spec.container_color, spec.icon, spec.icon_color);

  const int switch_right = bounds.Right() - pad_x;
  const int switch_w = canvas.Dp(52);
  const int text_x = badge_box.Right() + canvas.Dp(14);
  const int max_text_w = (switch_right - switch_w) - text_x - canvas.Dp(12);

  const int label_px = canvas.Dp(15);
  const std::string fitted = EllipsizeText(canvas, label, max_text_w, label_px,
                                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  canvas.DrawTextCenteredY(fitted, text_x, bounds.y, bounds.h, label_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                           theme.text_primary);

  DrawM3Switch(canvas, theme, switch_right, bounds.y + bounds.h / 2, spec.progress);
}

}  // namespace

void MenuPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                    const std::vector<std::string>& headers, const std::vector<std::string>& items,
                    size_t first_visible, int selection, bool show_back,
                    MenuPageLayout* out_layout, const MenuToggleState* toggle_state) {
  if (out_layout) {
    out_layout->back_bounds = Rect{};
    out_layout->items.clear();
    out_layout->max_visible_items = 0;
  }

  canvas.Clear(theme.bg);

  const int top_bar_bottom =
      Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, show_back, selection == -1,
                           out_layout ? &out_layout->back_bounds : nullptr);
  const int bottom_limit = canvas.Height() - std::max(margin_y, canvas.Dp(24));

  const int pad_x = std::max(margin_x, canvas.Dp(16));
  const int usable_w = canvas.Width() - 2 * pad_x;

  // Title & optional subtitle lines from menu headers.
  int y = top_bar_bottom + canvas.Dp(26);
  const std::string title = headers.empty() ? "Menu" : headers[0];
  const int title_px = canvas.Dp(26);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
  const std::string fitted_title = EllipsizeText(
      canvas, title, usable_w, title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
  canvas.DrawText(fitted_title, pad_x, y, title_px, text::Typeface::kGoogleSansFlex,
                  text::Weight::kMedium, theme.brand_title_white);
  y += title_h + canvas.Dp(6);

  if (headers.size() > 1) {
    const int sub_px = canvas.Dp(12);
    const int sub_h =
        canvas.TextLineHeight(sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
    size_t lines_drawn = 0;
    for (size_t i = 1; i < headers.size() && lines_drawn < 3; ++i) {
      if (headers[i].empty()) continue;
      auto wrapped = WrapText(canvas, headers[i], usable_w, sub_px,
                              text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                              3 - lines_drawn);
      for (const auto& line : wrapped) {
        canvas.DrawText(line, pad_x, y, sub_px, text::Typeface::kGoogleSansFlex,
                        text::Weight::kRegular, theme.text_secondary);
        y += sub_h + canvas.Dp(2);
        ++lines_drawn;
      }
    }
    y += canvas.Dp(10);
  } else {
    y += canvas.Dp(12);
  }

  // Compute how many items fit above bottom safe margin (aligned with SettingsLib/Spa Expressive).
  const int row_h = canvas.Dp(54);
  const int switch_row_h = canvas.Dp(64);
  const int danger_h = canvas.Dp(92);
  const int group_gap = canvas.Dp(2);        // SettingsSpace.extraSmall1
  const int isolated_gap = canvas.Dp(14);
  const int section_gap = canvas.Dp(20);     // SettingsSpace.small3
  const int section_px = canvas.Dp(14);      // labelLargeEmphasized
  const int section_h =
      canvas.TextLineHeight(section_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int section_label_gap = canvas.Dp(8);  // SettingsSpace.extraSmall4
  const int available_h = std::max(0, bottom_limit - y);
  const size_t max_visible =
      available_h >= row_h
          ? static_cast<size_t>((available_h + group_gap) / (row_h + group_gap))
          : 1;

  if (out_layout) {
    out_layout->max_visible_items = max_visible;
  }

  if (items.empty()) return;
  if (first_visible >= items.size()) first_visible = 0;
  const size_t end = std::min(items.size(), first_visible + max_visible);
  const size_t count = end - first_visible;

  // Draw preference cards in SettingsLib/Spa Expressive grouped-corner style.
  const int outer_r = canvas.Dp(20);  // SettingsRadius.large2
  const int inner_r = canvas.Dp(4);   // SettingsRadius.extraSmall2
  std::string_view active_section;

  for (size_t vi = 0; vi < count; ++vi) {
    const size_t idx = first_visible + vi;
    const auto switch_spec = MatchSwitchItem(items[idx], toggle_state);
    const std::string_view item_section = SectionHeaderForItem(title, items[idx]);
    const bool new_section = !item_section.empty() && item_section != active_section;
    const bool danger_hero = IsDangerHeroItem(items[idx]);
    const bool isolated = danger_hero || (items.size() >= 2 && IsIsolatedItem(items[idx]));
    const int item_h = danger_hero ? danger_h : (switch_spec.has_value() ? switch_row_h : row_h);

    if (new_section) {
      if (vi > 0) {
        y += section_gap;
      }
      if (y + section_h + section_label_gap + item_h > bottom_limit) break;
      canvas.DrawText(item_section, pad_x + canvas.Dp(8), y, section_px,
                      text::Typeface::kGoogleSansFlex, text::Weight::kBold, theme.primary);
      y += section_h + section_label_gap;
      active_section = item_section;
    } else if (vi > 0) {
      const bool prev_isolated =
          IsDangerHeroItem(items[idx - 1]) || (items.size() >= 2 && IsIsolatedItem(items[idx - 1]));
      y += (isolated || prev_isolated) ? isolated_gap : group_gap;
    }

    if (y + item_h > bottom_limit) break;

    const Rect card_rect{pad_x, y, usable_w, item_h};
    if (danger_hero) {
      DrawDangerHeroCard(canvas, theme, card_rect, items[idx], static_cast<int>(idx) == selection);
    } else {
      const std::string_view next_section =
          (vi + 1 < count) ? SectionHeaderForItem(title, items[idx + 1]) : std::string_view{};
      const bool first_in_group =
          isolated || vi == 0 || new_section ||
          (items.size() >= 2 && IsIsolatedItem(items[idx - 1]));
      const bool last_in_group =
          isolated || (vi + 1 == count) ||
          (!next_section.empty() && next_section != item_section) ||
          (y + item_h + group_gap + row_h > bottom_limit) ||
          (idx + 1 < items.size() && items.size() >= 2 && IsIsolatedItem(items[idx + 1]));
      const CornerRadii radii =
          CornerRadii::Grouped(first_in_group, last_in_group, outer_r, inner_r);
      if (switch_spec.has_value()) {
        DrawSwitchPreferenceCard(canvas, theme, card_rect, radii, *switch_spec, items[idx],
                                 static_cast<int>(idx) == selection);
      } else {
        DrawPreferenceCard(canvas, theme, card_rect, radii, MatchKnownIcon(items[idx], theme),
                           items[idx], static_cast<int>(idx) == selection);
      }
    }

    if (out_layout) {
      out_layout->items.push_back(MenuHitItem{card_rect, static_cast<int>(idx)});
    }
    y += item_h;
  }

  // Subtle pagination indicator on the top-right of the header when list scrolls.
  if (items.size() > max_visible) {
    const int cur = std::clamp(selection + 1, 1, static_cast<int>(items.size()));
    const std::string page_str = std::to_string(cur) + " / " + std::to_string(items.size());
    const int badge_px = canvas.Dp(11);
    const int badge_w = canvas.MeasureText(page_str, badge_px, text::Typeface::kGoogleSansFlex,
                                           text::Weight::kRegular);
    canvas.DrawText(page_str, canvas.Width() - pad_x - badge_w,
                    top_bar_bottom + canvas.Dp(32), badge_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kRegular, theme.text_secondary);
  }
}

}  // namespace recovery_ui::ui
