/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/widgets.h"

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

  const int pad_x = canvas.Dp(18);
  const int icon_px = canvas.Dp(23);
  const Rect icon_box{bounds.x + pad_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
  canvas.DrawIconCentered(icon, icon_box, icon_px, theme.text_primary);

  const int text_x = icon_box.Right() + canvas.Dp(12);
  canvas.DrawTextCenteredY(label, text_x, bounds.y, bounds.h, canvas.Dp(17),
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.text_primary);

  const int badge_d = canvas.Dp(24);
  DrawChevronBadge(canvas, theme, bounds.Right() - canvas.Dp(14) - badge_d / 2,
                   bounds.y + bounds.h / 2, badge_d);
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
  const CornerRadii radii = CornerRadii::Grouped(first, last, canvas.Dp(18), canvas.Dp(4));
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

}  // namespace recovery_ui::ui
