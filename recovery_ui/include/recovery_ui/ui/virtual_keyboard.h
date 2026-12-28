/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <string>
#include <vector>

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"

namespace recovery_ui::ui {

enum class KeyboardLayer {
  kAlpha,
  kSymbols,
  kSymbolsExt,
};

enum class ShiftState {
  kOff,
  kOnce,
  kCaps,
};

struct KeyHitResult {
  bool consumed = false;
  bool needs_redraw = false;
  std::string bytes;  // UTF-8 / control bytes to write to PTY.
};

class VirtualKeyboard {
 public:
  // Draws the Gboard-style dark keyboard (with optional 2-row terminal accessory bar) inside |bounds|.
  void Draw(Canvas& canvas, const Theme& theme, Rect bounds, bool show_terminal_bar = true);

  // Handles a tap at screen coordinate (x, y).
  KeyHitResult HandleTap(int x, int y);

  void ResetModifiers();

 private:
  enum class KeyKind {
    kText,
    kShift,
    kBackspace,
    kEnter,
    kSpace,
    kToggleSymbols,
    kToggleSymbolsExt,
    kToggleCtrl,
    kToggleAlt,
    kRawBytes,
  };

  struct KeyButton {
    Rect bounds;
    KeyKind kind = KeyKind::kText;
    std::string label;
    std::string payload;
  };

  KeyboardLayer layer_ = KeyboardLayer::kAlpha;
  ShiftState shift_ = ShiftState::kOff;
  bool ctrl_latched_ = false;
  bool alt_latched_ = false;
  std::vector<KeyButton> keys_;
};

}  // namespace recovery_ui::ui
