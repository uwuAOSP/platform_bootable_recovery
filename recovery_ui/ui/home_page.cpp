/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/home_page.h"

#include <algorithm>

#include "recovery_ui/ui/scaffold.h"
#include "recovery_ui/ui/widgets.h"

namespace recovery_ui::ui {

void HomePage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y, int selection,
                    std::array<Rect, kCardCount>* out_card_bounds) {
  canvas.Clear(theme.bg);

  const int top_bar_bottom =
      Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, /*show_back=*/false,
                           /*back_focused=*/false);

  const int pad_x = std::max(margin_x, canvas.Dp(20));
  const int usable_w = canvas.Width() - 2 * pad_x;
  const int gap = canvas.Dp(12);

  // Brand title: "uwuAOSP" (cyan Outfit Bold) + "Recovery" (white GoogleSansFlex Bold).
  int y = top_bar_bottom + canvas.Dp(34);
  const int title_px = canvas.Dp(26);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int brand_w =
      canvas.MeasureText("uwuAOSP", title_px, text::Typeface::kOutfit, text::Weight::kBold);
  canvas.DrawTextGradientCenteredY("uwuAOSP", pad_x, y, title_h, title_px, text::Typeface::kOutfit,
                                   text::Weight::kBold, theme.brand_gradient_start,
                                   theme.brand_gradient_mid, theme.brand_gradient_end);
  canvas.DrawTextCenteredY("Recovery", pad_x + brand_w + canvas.Dp(7), y, title_h, title_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.brand_title_white);

  y += title_h + canvas.Dp(24);

  const int hero_h = canvas.Dp(112);
  const int pill_h = canvas.Dp(54);
  const int tile_h = canvas.Dp(122);
  const int half_w = (usable_w - gap) / 2;

  const Rect install_rect{pad_x, y, usable_w, hero_h};
  const int row2_y = install_rect.Bottom() + gap;
  const int pill_w = (usable_w - pill_h - 2 * gap) / 2;
  const int logs_w = usable_w - pill_h - 2 * gap - pill_w;
  const Rect terminal_rect{pad_x, row2_y, pill_w, pill_h};
  const Rect logs_rect{terminal_rect.Right() + gap, row2_y, logs_w, pill_h};
  const Rect settings_rect{pad_x + usable_w - pill_h, row2_y, pill_h, pill_h};
  const int row3_y = row2_y + pill_h + gap;
  const Rect power_rect{pad_x, row3_y, half_w, tile_h};
  const Rect reset_rect{pad_x + half_w + gap, row3_y, usable_w - half_w - gap, tile_h};

  if (out_card_bounds) {
    (*out_card_bounds)[0] = install_rect;
    (*out_card_bounds)[1] = terminal_rect;
    (*out_card_bounds)[2] = logs_rect;
    (*out_card_bounds)[3] = settings_rect;
    (*out_card_bounds)[4] = power_rect;
    (*out_card_bounds)[5] = reset_rect;
  }

  DrawHeroCard(canvas, theme, install_rect, theme.tile_install, text::Icon::kInstall,
               "Install or update", selection == 0);
  DrawActionPill(canvas, theme, terminal_rect, theme.tile_terminal, text::Icon::kTerminal,
                 "Terminal", selection == 1);
  DrawActionPill(canvas, theme, logs_rect, theme.tile_terminal, text::Icon::kDescription,
                 "Logs", selection == 2);
  DrawCircleIconButton(canvas, theme, settings_rect, theme.tile_terminal, text::Icon::kSettings,
                       selection == 3);
  DrawTileCard(canvas, theme, power_rect, theme.tile_power, text::Icon::kPower, "Power",
               selection == 4);
  DrawTileCard(canvas, theme, reset_rect, theme.tile_reset, text::Icon::kTrash, "Reset",
               selection == 5);
}

}  // namespace recovery_ui::ui
