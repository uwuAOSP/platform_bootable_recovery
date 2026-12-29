/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/warning_page.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "recovery_ui/ui/scaffold.h"

namespace recovery_ui::ui {
namespace {

struct BulletItem {
  text::Icon icon;
  std::string text;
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

bool IsDestructiveLabel(std::string_view label) {
  return ContainsCI(label, "Format") || ContainsCI(label, "Factory") ||
         ContainsCI(label, "Wipe") || ContainsCI(label, "Erase") || label == "Yes";
}

bool IsCancelLabel(std::string_view label) {
  return ContainsCI(label, "Cancel") || label == "No";
}

bool IsBootFailureHeaders(const std::vector<std::string>& headers) {
  for (const auto& h : headers) {
    if (ContainsCI(h, "Can't load Android") || ContainsCI(h, "data may be corrupt")) {
      return true;
    }
  }
  return false;
}

std::string Ellipsize(const Canvas& canvas, std::string_view text, int max_w, int px,
                      text::Typeface typeface, text::Weight weight) {
  if (max_w <= 0) return "";
  if (canvas.MeasureText(text, px, typeface, weight) <= max_w) return std::string(text);
  constexpr std::string_view kDots = "...";
  const int dots_w = canvas.MeasureText(kDots, px, typeface, weight);
  if (dots_w >= max_w) return "...";
  size_t lo = 0;
  size_t hi = text.size();
  while (lo < hi) {
    const size_t mid = (lo + hi + 1) / 2;
    if (canvas.MeasureText(text.substr(0, mid), px, typeface, weight) + dots_w <= max_w) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  return std::string(text.substr(0, lo)) + "...";
}

std::vector<std::string> WrapParagraph(const Canvas& canvas, std::string_view text, int max_w,
                                       int px, text::Typeface typeface, text::Weight weight,
                                       size_t max_lines) {
  std::vector<std::string> lines;
  if (text.empty() || max_w <= 0 || max_lines == 0) return lines;
  size_t pos = 0;
  while (pos < text.size() && lines.size() < max_lines) {
    while (pos < text.size() && text[pos] == ' ') ++pos;
    if (pos >= text.size()) break;
    if (lines.size() + 1 == max_lines) {
      lines.push_back(Ellipsize(canvas, text.substr(pos), max_w, px, typeface, weight));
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

void DrawPillButton(Canvas& canvas, const Theme& theme, Rect bounds, Color fill, Color outline,
                    Color text_color, bool has_icon, text::Icon icon, std::string_view label,
                    bool focused) {
  const CornerRadii radii = CornerRadii::Uniform(bounds.h / 2);
  if (fill.a > 0) {
    canvas.FillRoundedRect(bounds, radii, fill);
  }
  if (outline.a > 0) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(1), outline);
  }
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int label_px = canvas.Dp(15);
  const int icon_px = canvas.Dp(20);
  const int gap = has_icon ? canvas.Dp(8) : 0;
  const int max_label_w = bounds.w - canvas.Dp(28) - (has_icon ? icon_px + gap : 0);
  const std::string fitted = Ellipsize(canvas, label, max_label_w, label_px,
                                       text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int label_w = canvas.MeasureText(fitted, label_px, text::Typeface::kGoogleSansFlex,
                                         text::Weight::kBold);
  const int content_w = (has_icon ? icon_px + gap : 0) + label_w;
  int cx = bounds.x + (bounds.w - content_w) / 2;

  if (has_icon) {
    const Rect icon_box{cx, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
    canvas.DrawIconCentered(icon, icon_box, icon_px, text_color);
    cx += icon_px + gap;
  }
  canvas.DrawTextCenteredY(fitted, cx, bounds.y, bounds.h, label_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold, text_color);
}

}  // namespace

bool WarningPage::ShouldUseWarningPage(const std::vector<std::string>& headers,
                                       const std::vector<std::string>& items) {
  if (headers.empty() || items.size() != 2) return false;
  if (IsBootFailureHeaders(headers)) return true;

  for (const auto& h : headers) {
    if (ContainsCI(h, "CAN NOT BE UNDONE") || ContainsCI(h, "CANNOT BE UNDONE") ||
        ContainsCI(h, "Wipe all user data") || ContainsCI(h, "Wipe cache") ||
        ContainsCI(h, "Format system") || ContainsCI(h, "Format data")) {
      return true;
    }
  }
  return false;
}

void WarningPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                       const std::vector<std::string>& headers,
                       const std::vector<std::string>& items, int selection, bool show_back,
                       MenuPageLayout* out_layout) {
  if (out_layout) {
    out_layout->back_bounds = Rect{};
    out_layout->items.clear();
    out_layout->max_visible_items = items.size();
  }

  const bool boot_failure = IsBootFailureHeaders(headers);
  canvas.Clear(theme.bg);

  const int top_bar_bottom =
      Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, show_back, selection == -1,
                           out_layout ? &out_layout->back_bounds : nullptr);

  // Extract optional "Reason: <...>" line passed by prompt_and_wipe_data() in recovery.cpp.
  std::string reboot_reason;
  for (const auto& h : headers) {
    constexpr std::string_view kPrefix = "Reason:";
    if (h.size() > kPrefix.size() && h.compare(0, kPrefix.size(), kPrefix) == 0) {
      size_t start = kPrefix.size();
      while (start < h.size() && h[start] == ' ') ++start;
      if (start < h.size()) {
        reboot_reason = h.substr(start);
        break;
      }
    }
  }

  const bool two_col = canvas.IsLandscape();
  const Rect content_frame = canvas.ContentFrame(margin_x, two_col ? 940.0f : 560.0f, 24.0f);
  const int col_gap = canvas.Dp(36);
  const int left_x = content_frame.x;
  const int left_w = two_col ? ((content_frame.w - col_gap) * 44 / 100) : content_frame.w;
  const int right_x = two_col ? (left_x + left_w + col_gap) : content_frame.x;
  const int right_w = two_col ? (content_frame.w - left_w - col_gap) : content_frame.w;
  const int pad_x = right_x;
  const int usable_w = right_w;

  const Color accent = boot_failure ? Color{255, 183, 77, 255} : theme.danger;
  const Color banner_bg = boot_failure ? Color{62, 44, 22, 255} : theme.tile_reset;

  // 2. Display headline.
  std::string headline = boot_failure ? "Can't load Android system" : "Wipe all user data?";
  if (!headers.empty()) {
    if (boot_failure) {
      const size_t dot = headers[0].find('.');
      headline = (dot != std::string::npos) ? headers[0].substr(0, dot) : headers[0];
    } else {
      headline = headers[0];
    }
  }

  int y = top_bar_bottom + canvas.Dp(two_col ? 28 : 22);
  const int title_px = canvas.Dp(two_col ? 30 : 28);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);

  if (two_col) {
    int ly = y;
    const int icon_px = canvas.Dp(44);
    canvas.DrawIconCentered(text::Icon::kWarning, Rect{left_x, ly, icon_px, icon_px}, icon_px,
                            accent);
    ly += icon_px + canvas.Dp(18);
    auto title_lines = WrapParagraph(canvas, headline, left_w, title_px,
                                     text::Typeface::kGoogleSansFlex, text::Weight::kMedium, 3);
    for (const auto& line : title_lines) {
      canvas.DrawText(line, left_x, ly, title_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kMedium, theme.brand_title_white);
      ly += title_h + canvas.Dp(3);
    }
  } else {
    // 1. Centered top accent icon on the same horizontal row as the top bar.
    const int bar_row_h = canvas.Dp(36);
    const Rect icon_band{0, top_bar_bottom - bar_row_h, canvas.Width(), bar_row_h};
    canvas.DrawIconCentered(text::Icon::kWarning, icon_band, canvas.Dp(40), accent);

    auto title_lines = WrapParagraph(canvas, headline, usable_w, title_px,
                                     text::Typeface::kGoogleSansFlex, text::Weight::kMedium, 2);
    for (const auto& line : title_lines) {
      canvas.DrawText(line, pad_x, y, title_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kMedium, theme.brand_title_white);
      y += title_h + canvas.Dp(3);
    }
    y += canvas.Dp(16);
  }

  // 3. Soft tonal alert banner (no border, icon + bold punchy warning).
  const std::string banner_text =
      boot_failure ? "Your data may be corrupt and Android could not start"
                   : "This action is permanent and cannot be undone";
  const int banner_pad_x = canvas.Dp(16);
  const int banner_pad_y = canvas.Dp(14);
  const int banner_icon_px = canvas.Dp(20);
  const int banner_gap = canvas.Dp(12);
  const int banner_px = canvas.Dp(13);
  const int banner_lh =
      canvas.TextLineHeight(banner_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int banner_text_w = usable_w - 2 * banner_pad_x - banner_icon_px - banner_gap;
  auto banner_lines = WrapParagraph(canvas, banner_text, banner_text_w, banner_px,
                                    text::Typeface::kGoogleSansFlex, text::Weight::kBold, 3);
  const int banner_text_h = static_cast<int>(banner_lines.size()) * banner_lh +
                            std::max(0, static_cast<int>(banner_lines.size()) - 1) * canvas.Dp(3);
  const int banner_h = std::max(banner_icon_px, banner_text_h) + 2 * banner_pad_y;
  const Rect banner_rect{pad_x, y, usable_w, banner_h};
  canvas.FillRoundedRect(banner_rect, CornerRadii::Uniform(canvas.Dp(16)), banner_bg);

  const Rect banner_icon_box{banner_rect.x + banner_pad_x,
                             banner_rect.y + (banner_h - banner_icon_px) / 2, banner_icon_px,
                             banner_icon_px};
  canvas.DrawIconCentered(text::Icon::kWarning, banner_icon_box, banner_icon_px, accent);

  int by = banner_rect.y + (banner_h - banner_text_h) / 2;
  const int bx = banner_icon_box.Right() + banner_gap;
  for (const auto& line : banner_lines) {
    canvas.DrawText(line, bx, by, banner_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                    theme.text_primary);
    by += banner_lh + canvas.Dp(3);
  }
  y = banner_rect.Bottom() + canvas.Dp(20);

  // 4. Structured bullet points.
  std::vector<BulletItem> bullets;
  if (boot_failure) {
    bullets = {
        {text::Icon::kRefresh,
         "Try restarting your device first. Temporary boot failures often recover without wiping."},
        {text::Icon::kTrash,
         "If this screen keeps appearing, a factory data reset will erase all user data to restore "
         "booting."},
    };
  } else {
    bullets = {
        {text::Icon::kTrash,
         "All apps, photos, files, and settings stored on this device will be permanently erased."},
        {text::Icon::kStorage,
         "System partitions and uwuAOSP Recovery will remain intact after formatting."},
    };
  }

  const int bullet_icon_px = canvas.Dp(18);
  const int bullet_gap = canvas.Dp(12);
  const int bullet_px = canvas.Dp(13);
  const int bullet_lh =
      canvas.TextLineHeight(bullet_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  const int bullet_text_w = usable_w - bullet_icon_px - bullet_gap;

  for (const auto& bullet : bullets) {
    auto lines = WrapParagraph(canvas, bullet.text, bullet_text_w, bullet_px,
                               text::Typeface::kGoogleSansFlex, text::Weight::kRegular, 4);
    const Rect b_icon_box{pad_x, y + canvas.Dp(1), bullet_icon_px, bullet_icon_px};
    canvas.DrawIconCentered(bullet.icon, b_icon_box, bullet_icon_px, theme.text_secondary);

    int ly = y;
    for (const auto& line : lines) {
      canvas.DrawText(line, pad_x + bullet_icon_px + bullet_gap, ly, bullet_px,
                      text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                      theme.text_secondary);
      ly += bullet_lh + canvas.Dp(3);
    }
    y = std::max(b_icon_box.Bottom(), ly) + canvas.Dp(12);
  }

  // 4b. Reboot reason detail card (when provided by recovery.cpp via "Reason: ...").
  if (!reboot_reason.empty()) {
    y += canvas.Dp(4);
    const int card_pad_x = canvas.Dp(16);
    const int card_pad_y = canvas.Dp(12);
    const int lbl_px = canvas.Dp(11);
    const int val_px = canvas.Dp(14);
    const int lbl_h =
        canvas.TextLineHeight(lbl_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
    const int val_h =
        canvas.TextLineHeight(val_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
    const int inner_w = usable_w - 2 * card_pad_x;
    auto val_lines = WrapParagraph(canvas, reboot_reason, inner_w, val_px,
                                   text::Typeface::kGoogleSansFlex, text::Weight::kBold, 2);
    const int val_block_h = static_cast<int>(val_lines.size()) * val_h +
                            std::max(0, static_cast<int>(val_lines.size()) - 1) * canvas.Dp(2);
    const int card_h = card_pad_y * 2 + lbl_h + canvas.Dp(4) + val_block_h;
    const Rect reason_rect{pad_x, y, usable_w, card_h};
    canvas.FillRoundedRect(reason_rect, CornerRadii::Uniform(canvas.Dp(16)), theme.surface);

    int ry = reason_rect.y + card_pad_y;
    canvas.DrawText("Reboot reason", reason_rect.x + card_pad_x, ry, lbl_px,
                    text::Typeface::kGoogleSansFlex, text::Weight::kRegular, theme.text_secondary);
    ry += lbl_h + canvas.Dp(4);
    for (const auto& line : val_lines) {
      canvas.DrawText(line, reason_rect.x + card_pad_x, ry, val_px,
                      text::Typeface::kGoogleSansFlex, text::Weight::kBold, theme.text_primary);
      ry += val_h + canvas.Dp(2);
    }
  }

  // 5. Stacked full-width pill buttons at bottom (filled primary/danger + outlined Cancel).
  if (items.size() == 2) {
    const int btn_h = canvas.Dp(50);
    const int btn_gap = canvas.Dp(10);
    const int bottom_safe = std::max(margin_y, canvas.Dp(26));
    const int btn1_y = canvas.Height() - bottom_safe - btn_h;
    const int btn0_y = btn1_y - btn_gap - btn_h;

    // Put the safe action (Cancel / Try again) at the bottom-most thumb position,
    // and the destructive action above it.
    const bool swap_visual_order = !IsDestructiveLabel(items[0]) && IsDestructiveLabel(items[1]);
    const size_t top_idx = swap_visual_order ? 1 : 0;
    const size_t bot_idx = swap_visual_order ? 0 : 1;

    auto draw_action = [&](const Rect& r, size_t idx) {
      const bool destructive = IsDestructiveLabel(items[idx]);
      const bool cancel = IsCancelLabel(items[idx]);
      const bool try_again = ContainsCI(items[idx], "Try again");
      const Color fill = destructive ? Color{198, 46, 62, 255}
                         : try_again ? Color{24, 136, 78, 255}
                         : cancel    ? Color{0, 0, 0, 0}
                                     : theme.surface_elevated;
      const Color outline = cancel ? theme.text_secondary.WithAlpha(110) : Color{0, 0, 0, 0};
      const Color fg = cancel ? theme.text_primary : theme.brand_title_white;
      const bool has_icon = destructive || try_again;
      const text::Icon icon = destructive ? text::Icon::kTrash : text::Icon::kRefresh;
      DrawPillButton(canvas, theme, r, fill, outline, fg, has_icon, icon, items[idx],
                     static_cast<int>(idx) == selection);
      if (out_layout) {
        out_layout->items.push_back(MenuHitItem{r, static_cast<int>(idx)});
      }
    };

    if (two_col) {
      const int half_w = (usable_w - btn_gap) / 2;
      draw_action(Rect{pad_x, btn1_y, half_w, btn_h}, bot_idx);
      draw_action(Rect{pad_x + half_w + btn_gap, btn1_y, usable_w - half_w - btn_gap, btn_h},
                  top_idx);
    } else {
      draw_action(Rect{pad_x, btn0_y, usable_w, btn_h}, top_idx);
      draw_action(Rect{pad_x, btn1_y, usable_w, btn_h}, bot_idx);
    }
  }
}

}  // namespace recovery_ui::ui
