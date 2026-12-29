/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/home_page.h"

#include <algorithm>

#include "recovery_ui/ui/device_info_page.h"
#include "recovery_ui/ui/scaffold.h"
#include "recovery_ui/ui/widgets.h"

namespace recovery_ui::ui {

void HomePage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y, int selection,
                    std::array<Rect, kCardCount>* out_card_bounds) {
  canvas.Clear(theme.bg);

  const int top_bar_bottom =
      Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, /*show_back=*/false,
                           /*back_focused=*/false);

  const int gap = canvas.Dp(12);

  Rect install_rect{}, terminal_rect{}, logs_rect{}, settings_rect{}, power_rect{}, reset_rect{},
      info_rect{};

  if (canvas.IsLandscape()) {
    const Rect frame = canvas.ContentFrame(margin_x, 940.0f, 24.0f);
    const int pane_gap = canvas.Dp(28);
    const int left_w = (frame.w - pane_gap) * 42 / 100;
    const int right_x = frame.x + left_w + pane_gap;
    const int right_w = frame.w - left_w - pane_gap;

    const int hero_h = canvas.Dp(124);
    const int pill_h = canvas.Dp(56);
    const int tile_h = canvas.Dp(132);
    const int right_total_h = hero_h + gap + pill_h + gap + tile_h;
    const int avail_h = canvas.Height() - top_bar_bottom - std::max(margin_y, canvas.Dp(24));
    const int right_y = top_bar_bottom + std::max(canvas.Dp(12), (avail_h - right_total_h) / 2);

    // Left pane: brand header + About device card, aligned with the right bento grid.
    const int title_px = canvas.Dp(32);
    const int title_h =
        canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
    const int brand_w =
        canvas.MeasureText("uwuAOSP", title_px, text::Typeface::kOutfit, text::Weight::kBold);
    const int rec_w = canvas.MeasureText("Recovery", title_px, text::Typeface::kGoogleSansFlex,
                                         text::Weight::kBold);
    const bool single_line_brand = (brand_w + canvas.Dp(8) + rec_w <= left_w);
    const int brand_block_h = single_line_brand ? title_h : (title_h * 2 + canvas.Dp(4));
    const int info_h = canvas.Dp(96);
    const int left_gap = canvas.Dp(28);
    const int left_total_h = brand_block_h + left_gap + info_h;
    int left_y = top_bar_bottom + std::max(canvas.Dp(12), (avail_h - left_total_h) / 2);

    canvas.DrawTextGradientCenteredY("uwuAOSP", frame.x, left_y, title_h, title_px,
                                     text::Typeface::kOutfit, text::Weight::kBold,
                                     theme.brand_gradient_start, theme.brand_gradient_mid,
                                     theme.brand_gradient_end);
    if (single_line_brand) {
      canvas.DrawTextCenteredY("Recovery", frame.x + brand_w + canvas.Dp(8), left_y, title_h,
                               title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                               theme.brand_title_white);
    } else {
      canvas.DrawTextCenteredY("Recovery", frame.x, left_y + title_h + canvas.Dp(4), title_h,
                               title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                               theme.brand_title_white);
    }
    info_rect = Rect{frame.x, left_y + brand_block_h + left_gap, left_w, info_h};

    // Right pane: 3-row action bento grid.
    const int half_w = (right_w - gap) / 2;
    install_rect = Rect{right_x, right_y, right_w, hero_h};
    const int row2_y = install_rect.Bottom() + gap;
    const int pill_w = (right_w - pill_h - 2 * gap) / 2;
    const int logs_w = right_w - pill_h - 2 * gap - pill_w;
    terminal_rect = Rect{right_x, row2_y, pill_w, pill_h};
    logs_rect = Rect{terminal_rect.Right() + gap, row2_y, logs_w, pill_h};
    settings_rect = Rect{right_x + right_w - pill_h, row2_y, pill_h, pill_h};
    const int row3_y = row2_y + pill_h + gap;
    power_rect = Rect{right_x, row3_y, half_w, tile_h};
    reset_rect = Rect{right_x + half_w + gap, row3_y, right_w - half_w - gap, tile_h};
  } else {
    const Rect frame = canvas.ContentFrame(margin_x, 560.0f, 20.0f);
    const int pad_x = frame.x;
    const int usable_w = frame.w;

    // Brand title: "uwuAOSP" (cyan Outfit Bold) + "Recovery" (white GoogleSansFlex Bold).
    int y = top_bar_bottom + canvas.Dp(34);
    const int title_px = canvas.Dp(26);
    const int title_h =
        canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
    const int brand_w =
        canvas.MeasureText("uwuAOSP", title_px, text::Typeface::kOutfit, text::Weight::kBold);
    canvas.DrawTextGradientCenteredY("uwuAOSP", pad_x, y, title_h, title_px,
                                     text::Typeface::kOutfit, text::Weight::kBold,
                                     theme.brand_gradient_start, theme.brand_gradient_mid,
                                     theme.brand_gradient_end);
    canvas.DrawTextCenteredY("Recovery", pad_x + brand_w + canvas.Dp(7), y, title_h, title_px,
                             text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                             theme.brand_title_white);

    y += title_h + canvas.Dp(24);

    const int hero_h = canvas.Dp(112);
    const int pill_h = canvas.Dp(54);
    const int tile_h = canvas.Dp(122);
    const int half_w = (usable_w - gap) / 2;

    install_rect = Rect{pad_x, y, usable_w, hero_h};
    const int row2_y = install_rect.Bottom() + gap;
    const int pill_w = (usable_w - pill_h - 2 * gap) / 2;
    const int logs_w = usable_w - pill_h - 2 * gap - pill_w;
    terminal_rect = Rect{pad_x, row2_y, pill_w, pill_h};
    logs_rect = Rect{terminal_rect.Right() + gap, row2_y, logs_w, pill_h};
    settings_rect = Rect{pad_x + usable_w - pill_h, row2_y, pill_h, pill_h};
    const int row3_y = row2_y + pill_h + gap;
    power_rect = Rect{pad_x, row3_y, half_w, tile_h};
    reset_rect = Rect{pad_x + half_w + gap, row3_y, usable_w - half_w - gap, tile_h};
    const int info_h = canvas.Dp(88);
    const int row4_y = row3_y + tile_h + gap;
    info_rect = Rect{pad_x, row4_y, usable_w, info_h};
  }

  if (out_card_bounds) {
    (*out_card_bounds)[0] = install_rect;
    (*out_card_bounds)[1] = terminal_rect;
    (*out_card_bounds)[2] = logs_rect;
    (*out_card_bounds)[3] = settings_rect;
    (*out_card_bounds)[4] = power_rect;
    (*out_card_bounds)[5] = reset_rect;
    (*out_card_bounds)[6] = info_rect;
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

  // Row 4: Sleek full-width bento card ("About device" + device model/codename).
  const Color about_fill{32, 46, 68, 255};  // Deep slate-blue harmonizing with home bento palette.
  const CornerRadii info_radii = CornerRadii::Uniform(canvas.Dp(22));
  canvas.FillRoundedRect(info_rect, info_radii, about_fill);
  if (selection == 6) {
    canvas.StrokeRoundedRect(info_rect, info_radii, canvas.Dp(2), theme.focus_ring);
  }

  const int card_pad = canvas.Dp(18);
  const int icon_px = canvas.Dp(22);
  const int icon_gap = canvas.Dp(10);
  const DeviceInfoSummary summary = DeviceInfoPage::CollectSummary();
  const int head_px = canvas.Dp(18);
  const int sub_px = canvas.Dp(13);
  const int head_h =
      canvas.TextLineHeight(head_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int sub_h =
      canvas.TextLineHeight(sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  const int title_row_h = std::max(icon_px, head_h);
  const int line_gap = canvas.Dp(5);
  const int block_h = title_row_h + line_gap + sub_h;
  const int block_y = info_rect.y + (info_rect.h - block_h) / 2;

  const Rect icon_box{info_rect.x + card_pad, block_y + (title_row_h - icon_px) / 2, icon_px,
                      icon_px};
  canvas.DrawIconCentered(text::Icon::kChip, icon_box, icon_px, Color{186, 214, 255, 255});
  canvas.DrawTextCenteredY("About device", icon_box.Right() + icon_gap, block_y, title_row_h,
                           head_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.text_primary);
  canvas.DrawText(summary.headline, info_rect.x + card_pad, block_y + title_row_h + line_gap,
                  sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                  Color{184, 204, 230, 255});

  const int chev_d = canvas.Dp(26);
  DrawChevronBadge(canvas, theme, info_rect.Right() - card_pad - chev_d / 2,
                   info_rect.y + info_rect.h / 2, chev_d);
}

void HomePage::DrawSidebar(Canvas& canvas, const Theme& theme, Rect pane, int margin_y,
                           int active_index, std::array<Rect, kCardCount>* out_card_bounds) {
  // Subtle elevated left rail background + 1dp hairline divider matching Settings two-pane.
  canvas.FillRect(pane, Color{15, 17, 22, 255});
  const int div_w = std::max(1, canvas.Dp(1));
  canvas.FillRect(Rect{pane.Right() - div_w, pane.y, div_w, pane.h}, Color{36, 40, 50, 255});

  const int pad_x = canvas.Dp(20);
  const int usable_w = std::max(1, pane.w - 2 * pad_x - div_w);
  const int x0 = pane.x + pad_x;
  const int gap = canvas.Dp(10);

  // Top brand header aligned with the detail pane's top bar.
  const int top_y = std::max(margin_y + canvas.Dp(12), canvas.Dp(20));
  const int title_px = canvas.Dp(22);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int brand_w =
      canvas.MeasureText("uwuAOSP", title_px, text::Typeface::kOutfit, text::Weight::kBold);
  int y = top_y + canvas.Dp(6);
  canvas.DrawTextGradientCenteredY("uwuAOSP", x0, y, title_h, title_px, text::Typeface::kOutfit,
                                   text::Weight::kBold, theme.brand_gradient_start,
                                   theme.brand_gradient_mid, theme.brand_gradient_end);
  canvas.DrawTextCenteredY("Recovery", x0 + brand_w + canvas.Dp(6), y, title_h, title_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.brand_title_white);
  y += title_h + canvas.Dp(22);

  // Compact vertical bento stack inside the 36.36% rail.
  const int hero_h = canvas.Dp(92);
  const int pill_h = canvas.Dp(48);
  const int tile_h = canvas.Dp(100);
  const int info_h = canvas.Dp(78);
  const int half_w = (usable_w - gap) / 2;

  const Rect install_rect{x0, y, usable_w, hero_h};
  const int row2_y = install_rect.Bottom() + gap;
  const int pill_w = (usable_w - pill_h - 2 * gap) / 2;
  const int logs_w = usable_w - pill_h - 2 * gap - pill_w;
  const Rect terminal_rect{x0, row2_y, pill_w, pill_h};
  const Rect logs_rect{terminal_rect.Right() + gap, row2_y, logs_w, pill_h};
  const Rect settings_rect{x0 + usable_w - pill_h, row2_y, pill_h, pill_h};
  const int row3_y = row2_y + pill_h + gap;
  const Rect power_rect{x0, row3_y, half_w, tile_h};
  const Rect reset_rect{x0 + half_w + gap, row3_y, usable_w - half_w - gap, tile_h};
  const int row4_y = row3_y + tile_h + gap;
  const Rect info_rect{x0, row4_y, usable_w, info_h};

  if (out_card_bounds) {
    (*out_card_bounds)[0] = install_rect;
    (*out_card_bounds)[1] = terminal_rect;
    (*out_card_bounds)[2] = logs_rect;
    (*out_card_bounds)[3] = settings_rect;
    (*out_card_bounds)[4] = power_rect;
    (*out_card_bounds)[5] = reset_rect;
    (*out_card_bounds)[6] = info_rect;
  }

  DrawHeroCard(canvas, theme, install_rect, theme.tile_install, text::Icon::kInstall,
               "Install or update", active_index == 0);
  DrawActionPill(canvas, theme, terminal_rect, theme.tile_terminal, text::Icon::kTerminal,
                 "Terminal", active_index == 1);
  DrawActionPill(canvas, theme, logs_rect, theme.tile_terminal, text::Icon::kDescription, "Logs",
                 active_index == 2);
  DrawCircleIconButton(canvas, theme, settings_rect, theme.tile_terminal, text::Icon::kSettings,
                       active_index == 3);
  DrawTileCard(canvas, theme, power_rect, theme.tile_power, text::Icon::kPower, "Power",
               active_index == 4);
  DrawTileCard(canvas, theme, reset_rect, theme.tile_reset, text::Icon::kTrash, "Reset",
               active_index == 5);

  const Color about_fill{32, 46, 68, 255};
  const CornerRadii info_radii = CornerRadii::Uniform(canvas.Dp(20));
  canvas.FillRoundedRect(info_rect, info_radii, about_fill);
  if (active_index == 6) {
    canvas.StrokeRoundedRect(info_rect, info_radii, canvas.Dp(2), theme.focus_ring);
  }

  const int card_pad = canvas.Dp(16);
  const int icon_px = canvas.Dp(20);
  const int icon_gap = canvas.Dp(8);
  const DeviceInfoSummary summary = DeviceInfoPage::CollectSummary();
  const int head_px = canvas.Dp(16);
  const int sub_px = canvas.Dp(12);
  const int head_h =
      canvas.TextLineHeight(head_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int sub_h =
      canvas.TextLineHeight(sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
  const int title_row_h = std::max(icon_px, head_h);
  const int line_gap = canvas.Dp(4);
  const int block_h = title_row_h + line_gap + sub_h;
  const int block_y = info_rect.y + (info_rect.h - block_h) / 2;

  const Rect icon_box{info_rect.x + card_pad, block_y + (title_row_h - icon_px) / 2, icon_px,
                      icon_px};
  canvas.DrawIconCentered(text::Icon::kChip, icon_box, icon_px, Color{186, 214, 255, 255});
  canvas.DrawTextCenteredY("About device", icon_box.Right() + icon_gap, block_y, title_row_h,
                           head_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.text_primary);
  canvas.DrawText(summary.headline, info_rect.x + card_pad, block_y + title_row_h + line_gap,
                  sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                  Color{184, 204, 230, 255});

  const int chev_d = canvas.Dp(24);
  DrawChevronBadge(canvas, theme, info_rect.Right() - card_pad - chev_d / 2,
                   info_rect.y + info_rect.h / 2, chev_d);
}

}  // namespace recovery_ui::ui
