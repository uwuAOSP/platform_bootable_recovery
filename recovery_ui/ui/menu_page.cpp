/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/menu_page.h"

#include <algorithm>
#include <cmath>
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

Color LerpColor(Color a, Color b, float t) {
  const float u = std::clamp(t, 0.0f, 1.0f);
  auto ch = [u](uint8_t x, uint8_t y) -> uint8_t {
    return static_cast<uint8_t>(std::clamp(std::lround(x + (y - x) * u), 0L, 255L));
  };
  return Color{ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), ch(a.a, b.a)};
}

}  // namespace

void MenuPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                    const std::vector<std::string>& headers, const std::vector<std::string>& items,
                    size_t first_visible, int selection, bool show_back,
                    MenuPageLayout* out_layout, const MenuToggleState* toggle_state,
                    float scroll_offset_px, Rect pane_bounds) {
  (void)first_visible;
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

  // Match Scaffold::DrawTopBar vertical metrics so pinned header aligns pixel-for-pixel.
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

  // Expanded Large Title & optional subtitle metrics.
  const std::string title = headers.empty() ? "Menu" : headers[0];
  const int title_px = canvas.Dp(26);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
  const int expanded_title_y = top_bar_bottom + canvas.Dp(26);
  const int content_base_y = expanded_title_y + title_h + canvas.Dp(6);
  const int collapse_range_px = std::max(1, content_base_y - (pinned_bottom + canvas.Dp(8)));

  std::vector<std::string> subtitle_lines;
  const int sub_px = canvas.Dp(12);
  const int sub_h =
      canvas.TextLineHeight(sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  if (headers.size() > 1) {
    for (size_t i = 1; i < headers.size() && subtitle_lines.size() < 3; ++i) {
      if (headers[i].empty()) continue;
      auto wrapped = WrapText(canvas, headers[i], usable_w, sub_px,
                              text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                              3 - subtitle_lines.size());
      for (auto& line : wrapped) {
        subtitle_lines.push_back(std::move(line));
      }
    }
  }

  // SettingsLib/Spa Expressive item metrics.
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
  const int outer_r = canvas.Dp(20);           // SettingsRadius.large2
  const int inner_r = canvas.Dp(4);            // SettingsRadius.extraSmall2

  // Pre-layout all items in document coordinates (relative to 0) so scroll bounds & group radii
  // are exact across the entire list.
  struct LaidOutItem {
    size_t idx = 0;
    int y = 0;
    int h = 0;
    bool danger_hero = false;
    bool first_in_group = false;
    bool last_in_group = false;
    bool new_section = false;
    int section_y = 0;
    std::string_view section_label;
    std::optional<SwitchItemSpec> switch_spec;
  };

  int doc_y = content_base_y;
  if (!subtitle_lines.empty()) {
    doc_y += static_cast<int>(subtitle_lines.size()) * (sub_h + canvas.Dp(2)) + canvas.Dp(10);
  } else {
    doc_y += canvas.Dp(12);
  }

  std::vector<LaidOutItem> laid_out;
  laid_out.reserve(items.size());
  std::string_view active_section;
  for (size_t idx = 0; idx < items.size(); ++idx) {
    const auto switch_spec = MatchSwitchItem(items[idx], toggle_state);
    const std::string_view item_section = SectionHeaderForItem(title, items[idx]);
    const bool new_section = !item_section.empty() && item_section != active_section;
    const bool danger_hero = IsDangerHeroItem(items[idx]);
    const bool isolated = danger_hero || (items.size() >= 2 && IsIsolatedItem(items[idx]));
    const int item_h = danger_hero ? danger_h : (switch_spec.has_value() ? switch_row_h : row_h);

    int sec_y = 0;
    if (new_section) {
      if (idx > 0) doc_y += section_gap;
      sec_y = doc_y;
      doc_y += section_h + section_label_gap;
      active_section = item_section;
    } else if (idx > 0) {
      const bool prev_isolated =
          IsDangerHeroItem(items[idx - 1]) || (items.size() >= 2 && IsIsolatedItem(items[idx - 1]));
      doc_y += (isolated || prev_isolated) ? isolated_gap : group_gap;
    }

    const std::string_view next_section =
        (idx + 1 < items.size()) ? SectionHeaderForItem(title, items[idx + 1]) : std::string_view{};
    const bool first_in_group =
        isolated || idx == 0 || new_section ||
        (items.size() >= 2 && IsIsolatedItem(items[idx - 1]));
    const bool last_in_group =
        isolated || (idx + 1 == items.size()) ||
        (!next_section.empty() && next_section != item_section) ||
        (idx + 1 < items.size() && items.size() >= 2 && IsIsolatedItem(items[idx + 1]));

    laid_out.push_back(LaidOutItem{
        .idx = idx,
        .y = doc_y,
        .h = item_h,
        .danger_hero = danger_hero,
        .first_in_group = first_in_group,
        .last_in_group = last_in_group,
        .new_section = new_section,
        .section_y = sec_y,
        .section_label = item_section,
        .switch_spec = switch_spec,
    });
    doc_y += item_h;
  }

  const int total_doc_bottom = doc_y + bottom_safe_pad;
  const int content_max_scroll = std::max(0, total_doc_bottom - canvas.Height());
  const int max_scroll_px = items.empty() ? 0 : std::max(collapse_range_px, content_max_scroll);
  const float scroll = std::clamp(scroll_offset_px, 0.0f, static_cast<float>(max_scroll_px));
  const int scroll_i = static_cast<int>(std::lround(scroll));
  const float collapse_t = std::clamp(scroll / static_cast<float>(collapse_range_px), 0.0f, 1.0f);

  const Rect viewport{pane.x, pinned_bottom, pane.w, std::max(1, pane.Bottom() - pinned_bottom)};
  if (out_layout) {
    out_layout->max_visible_items = std::max<size_t>(1, items.size());
    out_layout->collapse_range_px = collapse_range_px;
    out_layout->max_scroll_px = max_scroll_px;
    out_layout->scroll_viewport = viewport;
  }

  // 1. Draw scrollable document inside the viewport below the pinned TopAppBar.
  canvas.PushClip(viewport);

  // Expanded Large Title scrolls upward and fades out as the TopAppBar collapses.
  const float expanded_alpha = 1.0f - std::clamp(collapse_t / 0.65f, 0.0f, 1.0f);
  if (expanded_alpha > 0.01f) {
    const int ty = expanded_title_y - static_cast<int>(std::lround(scroll * 0.85f));
    const std::string fitted_title = EllipsizeText(
        canvas, title, usable_w, title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
    Color tcol = theme.brand_title_white;
    tcol.a = static_cast<uint8_t>(std::lround(expanded_alpha * 255.0f));
    canvas.DrawText(fitted_title, pad_x, ty, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, tcol);
  }

  // Optional subtitle lines below the Large Title.
  if (!subtitle_lines.empty()) {
    int sy = content_base_y - scroll_i;
    for (const auto& line : subtitle_lines) {
      if (sy + sub_h >= pinned_bottom && sy <= canvas.Height()) {
        canvas.DrawText(line, pad_x, sy, sub_px, text::Typeface::kGoogleSansFlex,
                        text::Weight::kRegular, theme.text_secondary);
      }
      sy += sub_h + canvas.Dp(2);
    }
  }

  // Preference sections and cards.
  for (const auto& item : laid_out) {
    if (item.new_section) {
      const int sy = item.section_y - scroll_i;
      if (sy + section_h >= pinned_bottom && sy <= canvas.Height()) {
        canvas.DrawText(item.section_label, pad_x + canvas.Dp(8), sy, section_px,
                        text::Typeface::kGoogleSansFlex, text::Weight::kBold, theme.primary);
      }
    }

    const int cy = item.y - scroll_i;
    if (cy + item.h < pinned_bottom || cy > canvas.Height()) {
      continue;
    }

    const Rect card_rect{pad_x, cy, usable_w, item.h};
    if (item.danger_hero) {
      DrawDangerHeroCard(canvas, theme, card_rect, items[item.idx],
                         static_cast<int>(item.idx) == selection);
    } else {
      const CornerRadii radii =
          CornerRadii::Grouped(item.first_in_group, item.last_in_group, outer_r, inner_r);
      if (item.switch_spec.has_value()) {
        DrawSwitchPreferenceCard(canvas, theme, card_rect, radii, *item.switch_spec,
                                 items[item.idx], static_cast<int>(item.idx) == selection);
      } else {
        DrawPreferenceCard(canvas, theme, card_rect, radii, MatchKnownIcon(items[item.idx], theme),
                           items[item.idx], static_cast<int>(item.idx) == selection);
      }
    }

    if (out_layout) {
      const Rect hit = card_rect.Intersect(viewport);
      if (!hit.Empty()) {
        out_layout->items.push_back(MenuHitItem{hit, static_cast<int>(item.idx)});
      }
    }
  }

  // Subtle right-edge scrollbar when content overflows the viewport.
  if (content_max_scroll > canvas.Dp(12)) {
    const int sb_w = std::max(2, canvas.Dp(3));
    const int sb_margin = canvas.Dp(4);
    const int track_top = pinned_bottom + canvas.Dp(8);
    const int track_h = std::max(canvas.Dp(24), canvas.Height() - track_top - bottom_safe_pad);
    const float visible_ratio =
        std::clamp(static_cast<float>(viewport.h) /
                       static_cast<float>(std::max(1, total_doc_bottom - pinned_bottom)),
                   0.12f, 0.9f);
    const int thumb_h = std::max(canvas.Dp(28), static_cast<int>(std::lround(track_h * visible_ratio)));
    const float scroll_frac = scroll / static_cast<float>(std::max(1, max_scroll_px));
    const int thumb_y =
        track_top + static_cast<int>(std::lround((track_h - thumb_h) * scroll_frac));
    canvas.FillRoundedRect(Rect{pane.Right() - sb_margin - sb_w, thumb_y, sb_w, thumb_h},
                           CornerRadii::Uniform(sb_w / 2), Color{255, 255, 255, 72});
  }

  canvas.PopClip();

  // 2. Draw Pinned TopAppBar on top of scrolled content (SettingsLib/Spa scrolledContainerColor).
  const float bar_tint_t = std::clamp((collapse_t - 0.55f) / 0.45f, 0.0f, 1.0f);
  const Color scrolled_bar_bg{27, 30, 34, 255};  // M3 dark surfaceContainer
  canvas.FillRect(Rect{pane.x, pane.y, pane.w, pinned_bottom},
                  LerpColor(theme.bg, scrolled_bar_bg, bar_tint_t));

  Rect back_bounds{};
  Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, show_back, selection == -1, &back_bounds,
                       pane.x);
  if (out_layout) {
    out_layout->back_bounds = back_bounds;
  }

  // Collapsed small title fades & settles into the pinned TopAppBar next to the Back button.
  const float collapsed_alpha = std::clamp((collapse_t - 0.40f) / 0.55f, 0.0f, 1.0f);
  if (collapsed_alpha > 0.01f) {
    const int small_px = canvas.Dp(18);
    // Align with SettingsLib/Spa CustomizedLargeTopAppBar smallTitle paddingStart = 12dp.
    const int small_x = show_back ? (back_bounds.Right() + canvas.Dp(12)) : pad_x;
    const int right_reserved = canvas.Dp(96);  // Clear top-right battery pill cleanly.
    const int max_small_w = std::max(0, pane.Right() - small_x - right_reserved);
    const std::string small_fitted = EllipsizeText(
        canvas, title, max_small_w, small_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
    const int settle_dy = static_cast<int>(std::lround((1.0f - collapsed_alpha) * canvas.Dp(5)));
    Color scol = theme.brand_title_white;
    scol.a = static_cast<uint8_t>(std::lround(collapsed_alpha * 255.0f));
    canvas.DrawTextCenteredY(small_fitted, small_x, top_y + settle_dy, bar_h, small_px,
                             text::Typeface::kGoogleSansFlex, text::Weight::kMedium, scol);
  }
}

}  // namespace recovery_ui::ui
