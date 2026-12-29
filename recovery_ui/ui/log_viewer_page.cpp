/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/log_viewer_page.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "recovery_ui/ui/scaffold.h"

namespace recovery_ui::ui {
namespace {

constexpr Color kLogSurfaceBg{10, 11, 15, 255};
constexpr Color kLogSurfaceBorder{44, 48, 60, 255};
constexpr Color kSearchBg{27, 30, 38, 255};
constexpr Color kSearchActiveBorder{141, 227, 253, 255};
constexpr Color kSearchIdleBorder{50, 54, 68, 255};
constexpr Color kNavBtnBg{34, 38, 48, 255};
constexpr Color kNavBtnDisabledBg{22, 24, 30, 255};
constexpr Color kNavBtnBorder{62, 68, 86, 255};
constexpr Color kScrollThumb{116, 122, 146, 175};
constexpr Color kMatchBg{120, 92, 32, 255};
constexpr Color kActiveMatchBg{141, 227, 253, 255};
constexpr Color kActiveMatchFg{12, 16, 24, 255};
constexpr Color kLogErrorFg{243, 139, 168, 255};
constexpr Color kLogWarnFg{249, 226, 175, 255};
constexpr Color kLogInfoFg{141, 227, 253, 255};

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

enum class ViewerGlyph { kSearch, kClose, kUp, kDown };

void DrawViewerGlyph(Canvas& canvas, ViewerGlyph glyph, Rect bounds, int size_px, Color color) {
  if (size_px <= 0 || bounds.Empty()) return;
  static std::vector<uint8_t> masks[4];
  static int mask_sizes[4] = {0, 0, 0, 0};
  const int idx = static_cast<int>(glyph);
  if (mask_sizes[idx] != size_px) {
    mask_sizes[idx] = size_px;
    masks[idx].assign(static_cast<size_t>(size_px) * size_px, 0);
    const float scale = 24.0f / static_cast<float>(size_px);
    const float aa = scale * 0.75f;
    for (int py = 0; py < size_px; ++py) {
      const float y = (static_cast<float>(py) + 0.5f) * scale;
      for (int px = 0; px < size_px; ++px) {
        const float x = (static_cast<float>(px) + 0.5f) * scale;
        float d = 1e9f;
        switch (glyph) {
          case ViewerGlyph::kSearch: {
            const float dx = x - 10.4f;
            const float dy = y - 10.4f;
            const float ring = std::fabs(std::sqrt(dx * dx + dy * dy) - 5.6f) - 1.05f;
            const float handle = SdSegment(x, y, 14.5f, 14.5f, 19.6f, 19.6f) - 1.15f;
            d = std::min(ring, handle);
            break;
          }
          case ViewerGlyph::kClose: {
            const float d1 = SdSegment(x, y, 6.8f, 6.8f, 17.2f, 17.2f);
            const float d2 = SdSegment(x, y, 17.2f, 6.8f, 6.8f, 17.2f);
            d = std::min(d1, d2) - 1.15f;
            break;
          }
          case ViewerGlyph::kUp: {
            const float d1 = SdSegment(x, y, 6.6f, 14.8f, 12.0f, 9.4f);
            const float d2 = SdSegment(x, y, 12.0f, 9.4f, 17.4f, 14.8f);
            d = std::min(d1, d2) - 1.15f;
            break;
          }
          case ViewerGlyph::kDown: {
            const float d1 = SdSegment(x, y, 6.6f, 9.4f, 12.0f, 14.8f);
            const float d2 = SdSegment(x, y, 12.0f, 14.8f, 17.4f, 9.4f);
            d = std::min(d1, d2) - 1.15f;
            break;
          }
        }
        const float cov = std::clamp(0.5f - d / (2.0f * aa), 0.0f, 1.0f);
        masks[idx][static_cast<size_t>(py) * size_px + px] =
            static_cast<uint8_t>(std::lround(cov * 255.0f));
      }
    }
  }
  const int ox = bounds.x + (bounds.w - size_px) / 2;
  const int oy = bounds.y + (bounds.h - size_px) / 2;
  canvas.DrawAlphaMask(masks[idx].data(), size_px, size_px, ox, oy, color);
}

std::string ToLowerAscii(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

Color LineColorFor(std::string_view line, const Theme& theme) {
  if (line.find(" E ") != std::string_view::npos || line.find("E:") == 0 ||
      line.find("ERROR") != std::string_view::npos ||
      line.find("failed") != std::string_view::npos ||
      line.find("Failed") != std::string_view::npos) {
    return kLogErrorFg;
  }
  if (line.find(" W ") != std::string_view::npos || line.find("W:") == 0 ||
      line.find("WARN") != std::string_view::npos) {
    return kLogWarnFg;
  }
  if (line.find("Step ") == 0 || line.find("===") != std::string_view::npos ||
      line.find("Starting ") == 0) {
    return kLogInfoFg;
  }
  return theme.text_primary;
}

}  // namespace

void LogViewerPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                         const LogViewerState& state, VirtualKeyboard& keyboard,
                         LogViewerLayout* out_layout) {
  LogViewerLayout layout{};
  canvas.Clear(theme.bg);

  const int top_bar_bottom = Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y,
                                                  /*show_back=*/true, /*back_focused=*/false,
                                                  &layout.back_bounds);

  // Compact file title inline with the top bar.
  const std::string title = state.title.empty() ? "Recovery Log" : state.title;
  const int title_px = canvas.Dp(17);
  canvas.DrawTextCenteredY(title, layout.back_bounds.Right() + canvas.Dp(12), layout.back_bounds.y,
                           layout.back_bounds.h, title_px, text::Typeface::kGoogleSansFlex,
                           text::Weight::kBold, theme.brand_title_white);

  const Rect content_frame = canvas.ContentFrame(margin_x, 960.0f, 14.0f);
  const int pad_x = content_frame.x;
  const int content_w = content_frame.w;

  // 1. Search bar row right below the top bar.
  const int search_y = top_bar_bottom + canvas.Dp(12);
  const int search_h = canvas.Dp(42);
  layout.search_bar_bounds = Rect{pad_x, search_y, content_w, search_h};
  const CornerRadii search_r = CornerRadii::Uniform(search_h / 2);
  canvas.FillRoundedRect(layout.search_bar_bounds, search_r, kSearchBg);
  canvas.StrokeRoundedRect(layout.search_bar_bounds, search_r, std::max(1, canvas.Dp(1)),
                           state.keyboard_open ? kSearchActiveBorder : kSearchIdleBorder);

  const int search_icon_px = canvas.Dp(18);
  const Rect search_icon_box{layout.search_bar_bounds.x + canvas.Dp(14), search_y, search_icon_px,
                             search_h};
  DrawViewerGlyph(canvas, ViewerGlyph::kSearch, search_icon_box, search_icon_px,
                  state.keyboard_open ? theme.brand_accent : theme.text_secondary);

  // Compute bottom region (either VirtualKeyboard when searching, or Page Up / Page Down bar).
  const int bottom_safe = std::max(margin_y / 3, canvas.Dp(10));
  const int kb_h = canvas.IsLandscape()
                       ? std::clamp((canvas.Height() * 34) / 100, canvas.Dp(185), canvas.Dp(245))
                       : std::clamp((canvas.Height() * 30) / 100, canvas.Dp(200), canvas.Dp(265));
  const int nav_h = canvas.Dp(46);
  const int content_top = search_y + search_h + canvas.Dp(10);
  const int content_bot = state.keyboard_open
                              ? (canvas.Height() - kb_h - bottom_safe - canvas.Dp(8))
                              : (canvas.Height() - std::max(margin_y, canvas.Dp(18)) - nav_h -
                                 canvas.Dp(12));
  layout.content_bounds =
      Rect{pad_x, content_top, content_w, std::max(canvas.Dp(80), content_bot - content_top)};

  // 2. Wrap log lines into fixed-width JetBrainsMono rows and find all matches.
  const int inner_pad_x = canvas.Dp(12);
  const int inner_pad_y = canvas.Dp(10);
  const int scrollbar_reserve = canvas.Dp(6);
  const Rect text_area{layout.content_bounds.x + inner_pad_x, layout.content_bounds.y + inner_pad_y,
                       std::max(1, layout.content_bounds.w - 2 * inner_pad_x - scrollbar_reserve),
                       std::max(1, layout.content_bounds.h - 2 * inner_pad_y)};

  const int mono_px = canvas.Dp(10);
  const int line_h =
      canvas.TextLineHeight(mono_px, text::Typeface::kJetBrainsMono, text::Weight::kRegular);
  const int row_step = line_h + canvas.Dp(3);
  const int cell_w = std::max(
      1, canvas.MeasureText("M", mono_px, text::Typeface::kJetBrainsMono, text::Weight::kRegular));
  const int max_cols = std::max(20, text_area.w / cell_w);
  const int visible_rows = std::max(1, text_area.h / row_step);

  struct VisualRow {
    std::string text;
    Color base_color;
  };
  std::vector<VisualRow> visual;
  visual.reserve(state.lines.size());
  for (const auto& raw : state.lines) {
    const Color base = LineColorFor(raw, theme);
    if (raw.empty()) {
      visual.push_back({"", base});
      continue;
    }
    for (size_t pos = 0; pos < raw.size(); pos += static_cast<size_t>(max_cols)) {
      visual.push_back({raw.substr(pos, static_cast<size_t>(max_cols)), base});
    }
  }

  struct MatchSpan {
    int visual_row;
    size_t col;
    size_t len;
  };
  std::vector<MatchSpan> matches;
  const std::string needle = ToLowerAscii(state.query);
  if (!needle.empty()) {
    for (int r = 0; r < static_cast<int>(visual.size()); ++r) {
      const std::string hay = ToLowerAscii(visual[static_cast<size_t>(r)].text);
      size_t pos = 0;
      while ((pos = hay.find(needle, pos)) != std::string::npos) {
        matches.push_back({r, pos, needle.size()});
        layout.match_visual_lines.push_back(r);
        pos += needle.size();
      }
    }
  }

  layout.match_count = static_cast<int>(matches.size());
  layout.total_visual_lines = static_cast<int>(visual.size());
  layout.visible_rows = visible_rows;
  layout.max_top_line = std::max(0, layout.total_visual_lines - visible_rows);
  const int top_line = std::clamp(state.top_visual_line, 0, layout.max_top_line);
  const int active_match =
      matches.empty() ? -1 : std::clamp(state.active_match, 0, layout.match_count - 1);

  // Draw search bar right-side controls (match count, prev, next, clear) and query text.
  int query_right = layout.search_bar_bounds.Right() - canvas.Dp(12);
  if (!state.query.empty()) {
    const int btn_s = canvas.Dp(28);
    const int btn_y = search_y + (search_h - btn_s) / 2;
    const int gap = canvas.Dp(4);

    layout.clear_query_bounds = Rect{query_right - btn_s, btn_y, btn_s, btn_s};
    DrawViewerGlyph(canvas, ViewerGlyph::kClose, layout.clear_query_bounds, canvas.Dp(16),
                    theme.text_secondary);
    query_right = layout.clear_query_bounds.x - gap;

    if (!matches.empty()) {
      layout.next_match_bounds = Rect{query_right - btn_s, btn_y, btn_s, btn_s};
      canvas.FillRoundedRect(layout.next_match_bounds, CornerRadii::Uniform(btn_s / 2), kNavBtnBg);
      DrawViewerGlyph(canvas, ViewerGlyph::kDown, layout.next_match_bounds, canvas.Dp(16),
                      theme.text_primary);
      query_right = layout.next_match_bounds.x - gap;

      layout.prev_match_bounds = Rect{query_right - btn_s, btn_y, btn_s, btn_s};
      canvas.FillRoundedRect(layout.prev_match_bounds, CornerRadii::Uniform(btn_s / 2), kNavBtnBg);
      DrawViewerGlyph(canvas, ViewerGlyph::kUp, layout.prev_match_bounds, canvas.Dp(16),
                      theme.text_primary);
      query_right = layout.prev_match_bounds.x - canvas.Dp(8);
    }

    char count_buf[32];
    if (matches.empty()) {
      std::snprintf(count_buf, sizeof(count_buf), "0/0");
    } else {
      std::snprintf(count_buf, sizeof(count_buf), "%d/%d", active_match + 1, layout.match_count);
    }
    const int cnt_px = canvas.Dp(11);
    const int cnt_w = canvas.MeasureText(count_buf, cnt_px, text::Typeface::kGoogleSansFlex,
                                         text::Weight::kBold);
    canvas.DrawTextCenteredY(count_buf, query_right - cnt_w, search_y, search_h, cnt_px,
                             text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                             matches.empty() ? kLogErrorFg : theme.brand_accent);
    query_right -= cnt_w + canvas.Dp(8);
  }

  const int qx = search_icon_box.Right() + canvas.Dp(10);
  const int query_px = canvas.Dp(13);
  canvas.PushClip(Rect{qx, search_y, std::max(1, query_right - qx), search_h});
  if (state.query.empty()) {
    canvas.DrawTextCenteredY("Search for...", qx, search_y, search_h, query_px,
                             text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                             theme.text_secondary);
  } else {
    canvas.DrawTextCenteredY(state.query, qx, search_y, search_h, query_px,
                             text::Typeface::kJetBrainsMono, text::Weight::kRegular,
                             theme.brand_title_white);
    if (state.keyboard_open) {
      const int qw = canvas.MeasureText(state.query, query_px, text::Typeface::kJetBrainsMono,
                                        text::Weight::kRegular);
      canvas.FillRect(
          Rect{qx + qw + canvas.Dp(1), search_y + canvas.Dp(11), std::max(2, canvas.Dp(2)),
               search_h - canvas.Dp(22)},
          theme.brand_accent);
    }
  }
  canvas.PopClip();

  // 3. Draw log container and visible lines with match highlighting.
  const CornerRadii log_r = CornerRadii::Uniform(canvas.Dp(18));
  canvas.FillRoundedRect(layout.content_bounds, log_r, kLogSurfaceBg);
  canvas.StrokeRoundedRect(layout.content_bounds, log_r, std::max(1, canvas.Dp(1)),
                           kLogSurfaceBorder);

  canvas.PushClip(text_area);
  if (visual.empty()) {
    canvas.DrawText("Log file is empty.", text_area.x, text_area.y, mono_px,
                    text::Typeface::kJetBrainsMono, text::Weight::kRegular, theme.text_secondary);
  } else {
    const int end_row = std::min(layout.total_visual_lines, top_line + visible_rows);
    int y = text_area.y;
    for (int r = top_line; r < end_row; ++r) {
      const auto& row = visual[static_cast<size_t>(r)];
      if (!row.text.empty()) {
        // Draw match highlights behind text for this row.
        for (int mi = 0; mi < layout.match_count; ++mi) {
          if (matches[static_cast<size_t>(mi)].visual_row != r) continue;
          const auto& m = matches[static_cast<size_t>(mi)];
          const int mx = text_area.x + static_cast<int>(m.col) * cell_w;
          const int mw = static_cast<int>(m.len) * cell_w;
          const bool is_active = (mi == active_match);
          canvas.FillRoundedRect(Rect{mx, y, mw, line_h}, CornerRadii::Uniform(canvas.Dp(2)),
                                 is_active ? kActiveMatchBg : kMatchBg);
        }
        canvas.DrawText(row.text, text_area.x, y, mono_px, text::Typeface::kJetBrainsMono,
                        text::Weight::kRegular, row.base_color);
        // Re-draw active match text in dark ink for crisp contrast on bright cyan highlight.
        if (active_match >= 0 && matches[static_cast<size_t>(active_match)].visual_row == r) {
          const auto& m = matches[static_cast<size_t>(active_match)];
          const int mx = text_area.x + static_cast<int>(m.col) * cell_w;
          canvas.DrawText(std::string_view(row.text).substr(m.col, m.len), mx, y, mono_px,
                          text::Typeface::kJetBrainsMono, text::Weight::kBold, kActiveMatchFg);
        }
      }
      y += row_step;
    }
  }
  canvas.PopClip();

  // Slim scrollbar inside the log card.
  if (layout.total_visual_lines > visible_rows) {
    const int track_top = layout.content_bounds.y + canvas.Dp(14);
    const int track_h = std::max(canvas.Dp(24), layout.content_bounds.h - canvas.Dp(28));
    const int thumb_w = std::max(2, canvas.Dp(3));
    const int thumb_x = layout.content_bounds.Right() - canvas.Dp(5) - thumb_w;
    const int thumb_h =
        std::clamp((track_h * visible_rows) / layout.total_visual_lines, canvas.Dp(24), track_h);
    const float frac =
        (layout.max_top_line > 0) ? (static_cast<float>(top_line) / layout.max_top_line) : 0.0f;
    const int thumb_y = track_top + static_cast<int>((track_h - thumb_h) * frac);
    canvas.FillRoundedRect(Rect{thumb_x, thumb_y, thumb_w, thumb_h},
                           CornerRadii::Uniform(thumb_w / 2), kScrollThumb);
  }

  // 4. Bottom control area: either VirtualKeyboard (when typing search) or Page Up / Page Down.
  if (state.keyboard_open) {
    const Rect kb_frame =
        canvas.IsTablet() ? canvas.ContentFrame(margin_x, 780.0f, 0.0f) : Rect{0, 0, canvas.Width(), canvas.Height()};
    const Rect kb_rect{kb_frame.x, canvas.Height() - kb_h - bottom_safe, kb_frame.w,
                       kb_h + bottom_safe};
    keyboard.Draw(canvas, theme, kb_rect, /*show_terminal_bar=*/false);
  } else {
    const int nav_y = layout.content_bounds.Bottom() + canvas.Dp(12);
    const int btn_w = canvas.Dp(110);
    const CornerRadii pill_r = CornerRadii::Uniform(nav_h / 2);

    const bool can_up = (top_line > 0);
    layout.page_up_bounds = Rect{pad_x, nav_y, btn_w, nav_h};
    canvas.FillRoundedRect(layout.page_up_bounds, pill_r, can_up ? kNavBtnBg : kNavBtnDisabledBg);
    canvas.StrokeRoundedRect(layout.page_up_bounds, pill_r, std::max(1, canvas.Dp(1)),
                             can_up ? kNavBtnBorder : kLogSurfaceBorder);
    {
      const Color fg = can_up ? theme.brand_title_white : theme.text_secondary;
      const int icon_px = canvas.Dp(18);
      const int lbl_px = canvas.Dp(13);
      const int tw = canvas.MeasureText("Prev", lbl_px, text::Typeface::kGoogleSansFlex,
                                        text::Weight::kBold);
      const int gw = icon_px + canvas.Dp(4) + tw;
      const int gx = layout.page_up_bounds.x + (layout.page_up_bounds.w - gw) / 2;
      DrawViewerGlyph(canvas, ViewerGlyph::kUp, Rect{gx, nav_y, icon_px, nav_h}, icon_px, fg);
      canvas.DrawTextCenteredY("Prev", gx + icon_px + canvas.Dp(4), nav_y, nav_h, lbl_px,
                               text::Typeface::kGoogleSansFlex, text::Weight::kBold, fg);
    }

    const bool can_down = (top_line < layout.max_top_line);
    layout.page_down_bounds = Rect{pad_x + content_w - btn_w, nav_y, btn_w, nav_h};
    canvas.FillRoundedRect(layout.page_down_bounds, pill_r,
                           can_down ? kNavBtnBg : kNavBtnDisabledBg);
    canvas.StrokeRoundedRect(layout.page_down_bounds, pill_r, std::max(1, canvas.Dp(1)),
                             can_down ? kNavBtnBorder : kLogSurfaceBorder);
    {
      const Color fg = can_down ? theme.brand_title_white : theme.text_secondary;
      const int icon_px = canvas.Dp(18);
      const int lbl_px = canvas.Dp(13);
      const int tw = canvas.MeasureText("Next", lbl_px, text::Typeface::kGoogleSansFlex,
                                        text::Weight::kBold);
      const int gw = tw + canvas.Dp(4) + icon_px;
      const int gx = layout.page_down_bounds.x + (layout.page_down_bounds.w - gw) / 2;
      canvas.DrawTextCenteredY("Next", gx, nav_y, nav_h, lbl_px, text::Typeface::kGoogleSansFlex,
                               text::Weight::kBold, fg);
      DrawViewerGlyph(canvas, ViewerGlyph::kDown,
                      Rect{gx + tw + canvas.Dp(4), nav_y, icon_px, nav_h}, icon_px, fg);
    }

    // Center page indicator.
    const int total_pages = std::max(1, (layout.total_visual_lines + visible_rows - 1) / visible_rows);
    const int cur_page = std::clamp((top_line / visible_rows) + 1, 1, total_pages);
    char page_buf[32];
    std::snprintf(page_buf, sizeof(page_buf), "%d / %d", cur_page, total_pages);
    const int p_px = canvas.Dp(13);
    const int pw = canvas.MeasureText(page_buf, p_px, text::Typeface::kGoogleSansFlex,
                                      text::Weight::kBold);
    canvas.DrawTextCenteredY(page_buf, pad_x + (content_w - pw) / 2, nav_y, nav_h, p_px,
                             text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                             theme.text_secondary);
  }

  if (out_layout) {
    *out_layout = std::move(layout);
  }
}

}  // namespace recovery_ui::ui
