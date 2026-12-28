/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <string_view>

#include "recovery_ui/font.h"
#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

void DrawChevronBadge(Canvas& canvas, const Theme& theme, int cx, int cy, int diameter);

void DrawHeroCard(Canvas& canvas, const Theme& theme, Rect bounds, Color fill, text::Icon icon,
                  std::string_view label, bool focused);

void DrawActionPill(Canvas& canvas, const Theme& theme, Rect bounds, Color fill, text::Icon icon,
                    std::string_view label, bool focused);

void DrawCircleIconButton(Canvas& canvas, const Theme& theme, Rect bounds, Color fill,
                          text::Icon icon, bool focused);

void DrawTileCard(Canvas& canvas, const Theme& theme, Rect bounds, Color fill, text::Icon icon,
                  std::string_view label, bool focused);

void DrawGroupedListItem(Canvas& canvas, const Theme& theme, Rect bounds, bool first, bool last,
                         text::Icon icon, Color icon_color, std::string_view label,
                         bool show_chevron, bool focused);

// Draws a 40dp circular tonal icon badge matching Launcher3 SettingsHomepageIcon.
void DrawTonalIconBadge(Canvas& canvas, Rect bounds, Color container_color, text::Icon icon,
                        Color icon_color);

// Draws a Material 3 Expressive Switch (52x32dp track, 24dp thumb with Check/Close glyph).
// |progress| in [0.0, 1.0] (0.0 = unchecked, 1.0 = checked).
void DrawM3Switch(Canvas& canvas, const Theme& theme, int right_x, int center_y, float progress);

}  // namespace recovery_ui::ui
