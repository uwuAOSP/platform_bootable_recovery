/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/install_confirm_page.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "recovery_ui/ui/scaffold.h"

namespace recovery_ui::ui {
namespace {

constexpr Color kConfirmAccentGreen{24, 136, 78, 255};
constexpr Color kConfirmAccentGreenFocus{34, 158, 92, 255};
constexpr Color kConfirmCardBg{27, 30, 38, 255};
constexpr Color kConfirmCancelBg{36, 39, 49, 255};
constexpr Color kConfirmCancelFocusBg{54, 58, 74, 255};
constexpr Color kConfirmCancelBorder{82, 88, 108, 255};

float SdSegment(float px, float py, float ax, float ay, float bx, float by) {
  const float pax = px - ax;
  const float pay = py - ay;
  const float bax = bx - ax;
  const float bay = by - ay;
  const float denom = bax * bax + bay * bay;
  const float h = denom > 1e-6f ? std::clamp((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
  const float dx = pax - bax * h;
  const float dy = pay - bay * h;
  return std::sqrt(dx * dx + dy * dy);
}

void DrawCloseIconCentered(Canvas& canvas, Rect bounds, int size_px, Color color) {
  if (size_px <= 0 || bounds.Empty()) return;
  static int cached_size = 0;
  static std::vector<uint8_t> cached_mask;
  if (cached_size != size_px) {
    cached_size = size_px;
    cached_mask.assign(static_cast<size_t>(size_px) * size_px, 0);
    const float scale = 24.0f / static_cast<float>(size_px);
    const float aa = scale * 0.75f;
    for (int py = 0; py < size_px; ++py) {
      const float y = (static_cast<float>(py) + 0.5f) * scale;
      for (int px = 0; px < size_px; ++px) {
        const float x = (static_cast<float>(px) + 0.5f) * scale;
        const float d1 = SdSegment(x, y, 6.2f, 6.2f, 17.8f, 17.8f);
        const float d2 = SdSegment(x, y, 17.8f, 6.2f, 6.2f, 17.8f);
        const float d = std::min(d1, d2) - 1.15f;
        const float cov = std::clamp(0.5f - d / (2.0f * aa), 0.0f, 1.0f);
        cached_mask[static_cast<size_t>(py) * size_px + px] =
            static_cast<uint8_t>(std::lround(cov * 255.0f));
      }
    }
  }
  const int ox = bounds.x + (bounds.w - size_px) / 2;
  const int oy = bounds.y + (bounds.h - size_px) / 2;
  canvas.DrawAlphaMask(cached_mask.data(), size_px, size_px, ox, oy, color);
}

std::vector<std::string> WrapChars(const Canvas& canvas, std::string_view text, int max_width,
                                   int pixel_size, text::Typeface typeface, text::Weight weight,
                                   size_t max_lines) {
  std::vector<std::string> lines;
  if (text.empty() || max_width <= 0) return lines;
  size_t pos = 0;
  while (pos < text.size() && lines.size() < max_lines) {
    size_t lo = 1;
    size_t hi = text.size() - pos;
    if (canvas.MeasureText(text.substr(pos), pixel_size, typeface, weight) <= max_width) {
      lo = hi;
    } else {
      while (lo < hi) {
        const size_t mid = (lo + hi + 1) / 2;
        if (canvas.MeasureText(text.substr(pos, mid), pixel_size, typeface, weight) <= max_width) {
          lo = mid;
        } else {
          hi = mid - 1;
        }
      }
    }
    std::string chunk(text.substr(pos, lo));
    pos += lo;
    if (lines.size() + 1 == max_lines && pos < text.size() && chunk.size() > 3) {
      chunk.resize(chunk.size() - 3);
      chunk += "...";
    }
    lines.push_back(std::move(chunk));
  }
  return lines;
}

std::string_view TrimLeft(std::string_view s) {
  while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
  return s;
}

}  // namespace

bool InstallConfirmPage::ShouldUseInstallConfirmPage(const std::vector<std::string>& headers,
                                                     const std::vector<std::string>& items) {
  if (headers.empty() || items.size() != 2) return false;
  return headers[0] == "Install this package?";
}

void InstallConfirmPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                              const std::vector<std::string>& headers,
                              const std::vector<std::string>& items, int selection, bool show_back,
                              MenuPageLayout* out_layout) {
  canvas.Clear(theme.bg);

  Rect back_bounds{};
  const int top_bar_bottom = Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, show_back,
                                                  /*back_focused=*/selection == -1, &back_bounds);

  const bool two_col = canvas.IsLandscape();
  const Rect content_frame = canvas.ContentFrame(margin_x, two_col ? 960.0f : 620.0f, 24.0f);
  const int col_gap = canvas.Dp(36);
  const int left_x = content_frame.x;
  const int left_w = two_col ? ((content_frame.w - col_gap) * 44 / 100) : content_frame.w;
  const int right_x = two_col ? (left_x + left_w + col_gap) : content_frame.x;
  const int right_w = two_col ? (content_frame.w - left_w - col_gap) : content_frame.w;

  const int pad_x = right_x;
  const int content_w = right_w;

  int y = top_bar_bottom + canvas.Dp(two_col ? 28 : 22);

  if (two_col) {
    // GlifScaffold two-column landscape: left column holds icon + title + description.
    int ly = y;
    const int icon_px = canvas.Dp(44);
    canvas.DrawIconGradientCentered(text::Icon::kInstall, Rect{left_x, ly, icon_px, icon_px},
                                    icon_px, theme.brand_gradient_start, theme.brand_gradient_mid,
                                    theme.brand_gradient_end);
    ly += icon_px + canvas.Dp(18);
    const int title_px = canvas.Dp(32);
    const int title_lh =
        canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
    canvas.DrawText("Install this package?", left_x, ly, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, theme.brand_title_white);
    ly += title_lh + canvas.Dp(12);
    const int desc_px = canvas.Dp(14);
    const int desc_lh =
        canvas.TextLineHeight(desc_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
    for (const auto& line :
         WrapChars(canvas, "Review the package details before installing to your device.", left_w,
                   desc_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular, 3)) {
      canvas.DrawText(line, left_x, ly, desc_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kRegular, theme.text_secondary);
      ly += desc_lh + canvas.Dp(3);
    }
  } else {
    // Centered Glif top icon aligned on the same row as the back button & battery pill.
    const int bar_row_h = canvas.Dp(36);
    const Rect top_icon_row{0, top_bar_bottom - bar_row_h, canvas.Width(), bar_row_h};
    canvas.DrawIconGradientCentered(text::Icon::kInstall, top_icon_row, canvas.Dp(40),
                                    theme.brand_gradient_start, theme.brand_gradient_mid,
                                    theme.brand_gradient_end);

    // Headline (no subtitle).
    const int title_px = canvas.Dp(30);
    const int title_lh =
        canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
    canvas.DrawText("Install this package?", pad_x, y, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, theme.brand_title_white);
    y += title_lh + canvas.Dp(22);
  }

  // Parse package filename + optional metadata ("Path:", "Size:", "Modified:") from headers.
  std::string filename = (headers.size() >= 2) ? headers[1] : "update.zip";
  std::vector<std::pair<std::string, std::string>> meta_rows;
  for (size_t i = 2; i < headers.size(); ++i) {
    const std::string_view h = headers[i];
    const size_t colon = h.find(':');
    if (colon != std::string_view::npos && colon > 0) {
      meta_rows.emplace_back(std::string(h.substr(0, colon)),
                             std::string(TrimLeft(h.substr(colon + 1))));
    }
  }

  // Package hero card: Material folder_zip icon + bold wrapped filename (no "PACKAGE" label).
  const int card_pad_x = canvas.Dp(18);
  const int card_pad_y = canvas.Dp(18);
  const int zip_icon_px = canvas.Dp(26);
  const int zip_gap = canvas.Dp(14);
  const int name_max_w = content_w - 2 * card_pad_x - zip_icon_px - zip_gap;
  const int name_px = canvas.Dp(16);
  const int name_lh =
      canvas.TextLineHeight(name_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const auto name_lines = WrapChars(canvas, filename, name_max_w, name_px,
                                    text::Typeface::kGoogleSansFlex, text::Weight::kBold, 3);
  const int name_block_h =
      std::max(zip_icon_px, static_cast<int>(name_lines.size()) * (name_lh + canvas.Dp(3)));
  const int card_h = card_pad_y * 2 + name_block_h;

  const Rect card_rect{pad_x, y, content_w, card_h};
  canvas.FillRoundedRect(card_rect, CornerRadii::Uniform(canvas.Dp(20)), kConfirmCardBg);

  const Rect zip_box{card_rect.x + card_pad_x, card_rect.y + card_pad_y, zip_icon_px, name_block_h};
  canvas.DrawIconCentered(text::Icon::kFolderZip, zip_box, zip_icon_px, theme.brand_accent);

  int ny = card_rect.y + card_pad_y +
           std::max(0, (name_block_h - static_cast<int>(name_lines.size()) * name_lh -
                        static_cast<int>(name_lines.size() > 0 ? name_lines.size() - 1 : 0) *
                            canvas.Dp(3)) /
                           2);
  const int nx = zip_box.Right() + zip_gap;
  for (const auto& line : name_lines) {
    canvas.DrawText(line, nx, ny, name_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                    theme.brand_title_white);
    ny += name_lh + canvas.Dp(3);
  }
  y += card_h + canvas.Dp(24);

  // WarningPage-style clean icon-led metadata rows (Path / Size / Modified).
  const int row_icon_px = canvas.Dp(20);
  const int row_gap = canvas.Dp(14);
  const int label_px = canvas.Dp(12);
  const int val_px = canvas.Dp(14);
  const int label_lh =
      canvas.TextLineHeight(label_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  const int val_lh =
      canvas.TextLineHeight(val_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int info_text_w = content_w - row_icon_px - row_gap;

  for (const auto& [label, value] : meta_rows) {
    text::Icon row_icon = text::Icon::kStorage;
    if (label == "Path") {
      row_icon = text::Icon::kFolder;
    } else if (label == "Size") {
      row_icon = text::Icon::kStorage;
    } else if (label == "Modified") {
      row_icon = text::Icon::kSchedule;
    }

    const int block_h = label_lh + canvas.Dp(3) + val_lh;
    const Rect icon_box{pad_x, y, row_icon_px, block_h};
    canvas.DrawIconCentered(row_icon, icon_box, row_icon_px, theme.text_secondary);

    const int tx = pad_x + row_icon_px + row_gap;
    canvas.DrawText(label, tx, y, label_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                    theme.text_secondary);
    const auto val_wrapped = WrapChars(canvas, value, info_text_w, val_px,
                                       text::Typeface::kGoogleSansFlex, text::Weight::kBold, 1);
    const std::string& val_text = val_wrapped.empty() ? value : val_wrapped[0];
    canvas.DrawText(val_text, tx, y + label_lh + canvas.Dp(3), val_px,
                    text::Typeface::kGoogleSansFlex, text::Weight::kBold, theme.text_primary);
    y += block_h + canvas.Dp(18);
  }

  // Bottom action bar: circular X cancel button (left) + wide green Install pill (right).
  const int bottom_safe = std::max(margin_y, canvas.Dp(24));
  const int btn_h = canvas.Dp(54);
  const int btn_y = canvas.Height() - bottom_safe - btn_h;
  const int gap = canvas.Dp(12);

  // Identify indices of Install (0) and Cancel (1) dynamically.
  int install_idx = 0;
  int cancel_idx = 1;
  if (items.size() == 2 && items[0] == "Cancel") {
    cancel_idx = 0;
    install_idx = 1;
  }

  const Rect cancel_rect{pad_x, btn_y, btn_h, btn_h};
  const Rect install_rect{cancel_rect.Right() + gap, btn_y, content_w - btn_h - gap, btn_h};

  const bool cancel_focused = (selection == cancel_idx);
  const CornerRadii circle_r = CornerRadii::Uniform(btn_h / 2);
  canvas.FillRoundedRect(cancel_rect, circle_r,
                         cancel_focused ? kConfirmCancelFocusBg : kConfirmCancelBg);
  canvas.StrokeRoundedRect(cancel_rect, circle_r, std::max(1, canvas.Dp(1)),
                           cancel_focused ? theme.focus_ring : kConfirmCancelBorder);
  DrawCloseIconCentered(canvas, cancel_rect, canvas.Dp(22), theme.brand_title_white);

  const bool install_focused = (selection == install_idx);
  const CornerRadii pill_r = CornerRadii::Uniform(btn_h / 2);
  canvas.FillRoundedRect(install_rect, pill_r,
                         install_focused ? kConfirmAccentGreenFocus : kConfirmAccentGreen);
  if (install_focused) {
    canvas.StrokeRoundedRect(install_rect, pill_r, canvas.Dp(2), theme.brand_title_white);
  }

  const std::string install_label =
      (install_idx < static_cast<int>(items.size())) ? items[install_idx] : "Install";
  const int btn_px = canvas.Dp(16);
  const int icon_px = canvas.Dp(20);
  const int inner_gap = canvas.Dp(8);
  const int tw = canvas.MeasureText(install_label, btn_px, text::Typeface::kGoogleSansFlex,
                                    text::Weight::kBold);
  const int group_w = icon_px + inner_gap + tw;
  const int gx = install_rect.x + (install_rect.w - group_w) / 2;
  canvas.DrawIconCentered(text::Icon::kInstall, Rect{gx, install_rect.y, icon_px, install_rect.h},
                          icon_px, theme.brand_title_white);
  canvas.DrawTextCenteredY(install_label, gx + icon_px + inner_gap, install_rect.y, install_rect.h,
                           btn_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.brand_title_white);

  if (out_layout) {
    out_layout->back_bounds = back_bounds;
    out_layout->items.clear();
    out_layout->items.push_back(MenuHitItem{install_rect, install_idx});
    out_layout->items.push_back(MenuHitItem{cancel_rect, cancel_idx});
    out_layout->max_visible_items = items.size();
  }
}

}  // namespace recovery_ui::ui
