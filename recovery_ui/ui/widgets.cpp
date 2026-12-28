/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/widgets.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace recovery_ui::ui {

void DrawChevronBadge(Canvas& canvas, const Theme& theme, int cx, int cy, int diameter) {
  const int r = diameter / 2;
  const Rect box{cx - r, cy - r, diameter, diameter};
  canvas.FillRoundedRect(box, CornerRadii::Uniform(r), theme.chevron_bg);
  canvas.DrawIconCentered(text::Icon::kChevron, box, (diameter * 3) / 4,
                          theme.text_primary.WithAlpha(220));
}

void DrawHeroCard(Canvas& canvas, const Theme& theme, Rect bounds, Color fill, text::Icon icon,
                  std::string_view label, bool focused) {
  const CornerRadii radii = CornerRadii::Uniform(canvas.Dp(22));
  canvas.FillRoundedRect(bounds, radii, fill);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int pad_x = canvas.Dp(20);
  const int icon_px = canvas.Dp(26);
  const Rect icon_box{bounds.x + pad_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
  canvas.DrawIconCentered(icon, icon_box, icon_px, theme.text_primary);

  const int text_x = icon_box.Right() + canvas.Dp(14);
  canvas.DrawTextCenteredY(label, text_x, bounds.y, bounds.h, canvas.Dp(18),
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.text_primary);

  const int badge_d = canvas.Dp(26);
  DrawChevronBadge(canvas, theme, bounds.Right() - pad_x - badge_d / 2, bounds.y + bounds.h / 2,
                   badge_d);
}

void DrawActionPill(Canvas& canvas, const Theme& theme, Rect bounds, Color fill, text::Icon icon,
                    std::string_view label, bool focused) {
  const CornerRadii radii = CornerRadii::Uniform(bounds.h / 2);
  canvas.FillRoundedRect(bounds, radii, fill);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int icon_px = canvas.Dp(20);
  const int gap = canvas.Dp(8);
  const int text_px = canvas.Dp(16);
  const int text_w =
      canvas.MeasureText(label, text_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int content_w = icon_px + gap + text_w;
  const int start_x = bounds.x + std::max(canvas.Dp(12), (bounds.w - content_w) / 2);

  const Rect icon_box{start_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
  canvas.DrawIconCentered(icon, icon_box, icon_px, theme.text_primary);
  canvas.DrawTextCenteredY(label, icon_box.Right() + gap, bounds.y, bounds.h, text_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.text_primary);
}

void DrawCircleIconButton(Canvas& canvas, const Theme& theme, Rect bounds, Color fill,
                          text::Icon icon, bool focused) {
  const int radius = std::min(bounds.w, bounds.h) / 2;
  const CornerRadii radii = CornerRadii::Uniform(radius);
  canvas.FillRoundedRect(bounds, radii, fill);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }
  canvas.DrawIconCentered(icon, bounds, canvas.Dp(24), theme.text_primary);
}

void DrawTileCard(Canvas& canvas, const Theme& theme, Rect bounds, Color fill, text::Icon icon,
                  std::string_view label, bool focused) {
  const CornerRadii radii = CornerRadii::Uniform(canvas.Dp(20));
  canvas.FillRoundedRect(bounds, radii, fill);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int pad = canvas.Dp(18);
  const int icon_px = canvas.Dp(26);
  const Rect icon_box{bounds.x + pad, bounds.y + pad, icon_px, icon_px};
  canvas.DrawIconCentered(icon, icon_box, icon_px, theme.text_primary);

  const int badge_d = canvas.Dp(24);
  const int bottom_row_h = badge_d;
  const int bottom_row_y = bounds.Bottom() - pad - bottom_row_h;

  canvas.DrawTextCenteredY(label, bounds.x + pad, bottom_row_y, bottom_row_h, canvas.Dp(17),
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.text_primary);
  DrawChevronBadge(canvas, theme, bounds.Right() - canvas.Dp(16) - badge_d / 2,
                   bottom_row_y + bottom_row_h / 2, badge_d);
}

void DrawGroupedListItem(Canvas& canvas, const Theme& theme, Rect bounds, bool first, bool last,
                         text::Icon icon, Color icon_color, std::string_view label,
                         bool show_chevron, bool focused) {
  const CornerRadii radii = CornerRadii::Grouped(first, last, canvas.Dp(20), canvas.Dp(4));
  canvas.FillRoundedRect(bounds, radii, theme.surface);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const int pad_x = canvas.Dp(18);
  const int icon_px = canvas.Dp(22);
  const Rect icon_box{bounds.x + pad_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
  canvas.DrawIconCentered(icon, icon_box, icon_px, icon_color);

  const int text_x = icon_box.Right() + canvas.Dp(14);
  canvas.DrawTextCenteredY(label, text_x, bounds.y, bounds.h, canvas.Dp(16),
                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                           theme.text_primary);

  if (show_chevron) {
    const int badge_d = canvas.Dp(24);
    DrawChevronBadge(canvas, theme, bounds.Right() - canvas.Dp(14) - badge_d / 2,
                     bounds.y + bounds.h / 2, badge_d);
  }
}

void DrawTonalIconBadge(Canvas& canvas, Rect bounds, Color container_color, text::Icon icon,
                        Color icon_color) {
  const int radius = std::min(bounds.w, bounds.h) / 2;
  canvas.FillRoundedRect(bounds, CornerRadii::Uniform(radius), container_color);
  const int icon_px = std::max(1, (std::min(bounds.w, bounds.h) * 52) / 100);
  canvas.DrawIconCentered(icon, bounds, icon_px, icon_color);
}

namespace {

Color LerpColor(Color a, Color b, float t) {
  const float u = std::clamp(t, 0.0f, 1.0f);
  auto ch = [u](uint8_t x, uint8_t y) -> uint8_t {
    return static_cast<uint8_t>(std::clamp(std::lround(x + (y - x) * u), 0L, 255L));
  };
  return Color{ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), ch(a.a, b.a)};
}

float DistToSegment(float px, float py, float ax, float ay, float bx, float by) {
  const float vx = bx - ax;
  const float vy = by - ay;
  const float wx = px - ax;
  const float wy = py - ay;
  const float len2 = vx * vx + vy * vy;
  const float t = (len2 > 1e-6f) ? std::clamp((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
  const float dx = wx - vx * t;
  const float dy = wy - vy * t;
  return std::sqrt(dx * dx + dy * dy);
}

void DrawSwitchThumbGlyph(Canvas& canvas, int cx, int cy, int icon_px, bool is_check, Color color) {
  if (icon_px <= 2 || color.a == 0) return;
  const int s = icon_px;
  std::vector<uint8_t> mask(static_cast<size_t>(s) * static_cast<size_t>(s), 0);
  // Material 24dp icon grid uses a ~2.0-2.2dp stroke (~9% of box -> half-width ~0.048-0.056).
  // Slightly trim Close (X) to compensate for the center intersection's optical weight.
  const float stroke_r =
      std::max(0.75f, static_cast<float>(s) * (is_check ? 0.056f : 0.050f));

  for (int y = 0; y < s; ++y) {
    const float py = (static_cast<float>(y) + 0.5f) / static_cast<float>(s);
    for (int x = 0; x < s; ++x) {
      const float px = (static_cast<float>(x) + 0.5f) / static_cast<float>(s);
      float d_norm = 1e9f;
      if (is_check) {
        // Material Check icon (24px grid): (4.5, 12.5) -> (9.5, 17.5) -> (19.5, 7.5)
        const float d1 = DistToSegment(px, py, 0.19f, 0.52f, 0.40f, 0.73f);
        const float d2 = DistToSegment(px, py, 0.40f, 0.73f, 0.81f, 0.31f);
        d_norm = std::min(d1, d2);
      } else {
        // Material Close icon (24px grid): (6, 6)-(18, 18) & (18, 6)-(6, 18)
        const float d1 = DistToSegment(px, py, 0.25f, 0.25f, 0.75f, 0.75f);
        const float d2 = DistToSegment(px, py, 0.75f, 0.25f, 0.25f, 0.75f);
        d_norm = std::min(d1, d2);
      }
      const float d_px = d_norm * static_cast<float>(s);
      const float cov = std::clamp(0.5f + (stroke_r - d_px), 0.0f, 1.0f);
      mask[static_cast<size_t>(y) * static_cast<size_t>(s) + static_cast<size_t>(x)] =
          static_cast<uint8_t>(std::lround(cov * 255.0f));
    }
  }
  canvas.DrawAlphaMask(mask.data(), s, s, cx - s / 2, cy - s / 2, color);
}

}  // namespace

void DrawM3Switch(Canvas& canvas, const Theme& theme, int right_x, int center_y, float progress) {
  const float t = std::clamp(progress, 0.0f, 1.0f);

  // Official AndroidX SwitchTokens: 52dp x 32dp track, 2dp outline, 24dp icon handle, 16dp glyph.
  const int track_w = canvas.Dp(52);
  const int track_h = canvas.Dp(32);
  const int outline_w = std::max(1, canvas.Dp(2));
  const Rect track{right_x - track_w, center_y - track_h / 2, track_w, track_h};
  const CornerRadii track_radii = CornerRadii::Uniform(track_h / 2);

  const Color off_track{0x2B, 0x2F, 0x36, 0xFF};      // surfaceContainerHighest
  const Color on_track = theme.primary;                // primary (#89B4FA)
  const Color off_outline{0x8E, 0x91, 0x8F, 0xFF};    // outline
  const Color off_thumb{0x93, 0x8F, 0x99, 0xFF};      // outline / unselected handle
  const Color on_thumb{0x06, 0x2E, 0x6F, 0xFF};       // onPrimary

  canvas.FillRoundedRect(track, track_radii, LerpColor(off_track, on_track, t));
  if (t < 0.99f) {
    Color border = off_outline;
    border.a = static_cast<uint8_t>(std::lround((1.0f - t) * 255.0f));
    canvas.StrokeRoundedRect(track, track_radii, outline_w, border);
  }

  // Expressive thumb slides smoothly with subtle mid-flight horizontal stretch.
  const int base_d = canvas.Dp(24);
  const float stretch = std::sin(t * 3.14159265f) * static_cast<float>(canvas.Dp(4));
  const int thumb_w = base_d + static_cast<int>(std::lround(stretch));
  const int thumb_h = base_d;
  const int pad = (track_h - base_d) / 2;
  const float start_cx = static_cast<float>(track.x + pad + base_d / 2);
  const float end_cx = static_cast<float>(track.Right() - pad - base_d / 2);
  const int thumb_cx = static_cast<int>(std::lround(start_cx + (end_cx - start_cx) * t));
  const Rect thumb_rect{thumb_cx - thumb_w / 2, center_y - thumb_h / 2, thumb_w, thumb_h};

  canvas.FillRoundedRect(thumb_rect, CornerRadii::Uniform(thumb_h / 2),
                         LerpColor(off_thumb, on_thumb, t));

  const int glyph_px = canvas.Dp(16);
  if (t < 0.5f) {
    Color x_col = off_track;
    x_col.a = static_cast<uint8_t>(std::lround((1.0f - t * 2.0f) * 255.0f));
    DrawSwitchThumbGlyph(canvas, thumb_cx, center_y, glyph_px, /*is_check=*/false, x_col);
  } else {
    Color check_col = on_track;
    check_col.a = static_cast<uint8_t>(std::lround((t * 2.0f - 1.0f) * 255.0f));
    DrawSwitchThumbGlyph(canvas, thumb_cx, center_y, glyph_px, /*is_check=*/true, check_col);
  }
}

}  // namespace recovery_ui::ui
