/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <string_view>
#include <vector>

#include "recovery_ui/font.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

class Canvas {
 public:
  Canvas(int width, int height);

  int Width() const {
    return width_;
  }
  int Height() const {
    return height_;
  }
  float Scale() const {
    return scale_;
  }
  int Dp(float value) const;

  void PushClip(Rect rect);
  void PopClip();
  Rect ClipRect() const;

  void Clear(Color color);
  void FillRect(Rect rect, Color color);
  void FillRoundedRect(Rect rect, CornerRadii radii, Color color);
  void StrokeRoundedRect(Rect rect, CornerRadii radii, int stroke_width, Color color);
  void FillCircle(int cx, int cy, int diameter, Color color);

  int MeasureText(std::string_view text, int pixel_size, text::Typeface typeface,
                  text::Weight weight = text::Weight::kRegular) const;
  int TextLineHeight(int pixel_size, text::Typeface typeface,
                     text::Weight weight = text::Weight::kRegular) const;

  void DrawText(std::string_view text, int x, int y, int pixel_size, text::Typeface typeface,
                text::Weight weight, Color color);
  // Draws text vertically centered within [top, top + height) using optical ink bounds.
  void DrawTextCenteredY(std::string_view text, int x, int top, int height, int pixel_size,
                         text::Typeface typeface, text::Weight weight, Color color);
  // Draws text with a 3-stop horizontal linear gradient (start -> mid -> end).
  void DrawTextGradientCenteredY(std::string_view text, int x, int top, int height, int pixel_size,
                                 text::Typeface typeface, text::Weight weight, Color start_color,
                                 Color mid_color, Color end_color);

  void DrawIcon(text::Icon icon, int x, int y, int pixel_size, Color color,
                text::IconVariant variant = text::IconVariant::kOutlined);
  // Draws icon optically centered inside bounds using its non-zero alpha bounding box.
  void DrawIconCentered(text::Icon icon, Rect bounds, int pixel_size, Color color,
                        text::IconVariant variant = text::IconVariant::kOutlined);
  // Draws icon optically centered with a 3-stop linear gradient (matching Updater icon palette).
  void DrawIconGradientCentered(text::Icon icon, Rect bounds, int pixel_size, Color start_color,
                                Color mid_color, Color end_color,
                                text::IconVariant variant = text::IconVariant::kOutlined);
  // Draws a caller-provided 8-bit alpha mask (width * height bytes) tinted with |color|.
  void DrawAlphaMask(const uint8_t* alpha, int width, int height, int x, int y, Color color);

 private:
  void DrawAlphaMaskClipped(const uint8_t* alpha, int src_w, int src_h, int x, int y, Color color);

  int width_;
  int height_;
  float scale_;
  std::vector<Rect> clip_stack_;
};

}  // namespace recovery_ui::ui
