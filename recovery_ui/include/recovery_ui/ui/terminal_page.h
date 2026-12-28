/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "recovery_ui/ui/canvas.h"
#include "recovery_ui/ui/theme.h"
#include "recovery_ui/ui/virtual_keyboard.h"

namespace recovery_ui::ui {

struct TermCell {
  uint32_t cp = ' ';
  Color fg{232, 234, 240, 255};
  Color bg{0, 0, 0, 0};
  bool has_fg = false;
  bool has_bg = false;
  bool bold = false;
};

using TermLine = std::vector<TermCell>;

class TerminalBuffer {
 public:
  explicit TerminalBuffer(size_t max_lines = 400);

  void Feed(const char* data, size_t len);
  void Clear();
  std::vector<TermLine> SnapshotLines() const;
  size_t CursorCol() const;

 private:
  enum class ParseState {
    kNormal,
    kEsc,
    kCsi,
    kOsc,
  };

  void HandleCsi(char final_byte);
  void HandleSgr();
  void PutCodepoint(uint32_t cp);

  mutable std::mutex mutex_;
  size_t max_lines_;
  std::deque<TermLine> lines_;
  size_t cursor_col_ = 0;
  ParseState state_ = ParseState::kNormal;
  std::string csi_params_;

  // Active SGR text style.
  Color cur_fg_{232, 234, 240, 255};
  Color cur_bg_{0, 0, 0, 0};
  bool has_fg_ = false;
  bool has_bg_ = false;
  bool bold_ = false;
  bool dim_ = false;
  bool reverse_ = false;

  // Incremental UTF-8 decoder state.
  uint32_t utf8_cp_ = 0;
  int utf8_rem_ = 0;
};

struct TerminalLayout {
  Rect back_bounds;
  Rect output_bounds;
  Rect keyboard_bounds;
  Rect scroll_bottom_bounds;
  int visible_rows = 24;
  int visible_cols = 48;
  int max_scroll = 0;
};

struct TerminalDeviceInfo {
  std::string device;
  std::string arch;
  std::string slot;
  std::string kernel;
};

class TerminalPage {
 public:
  static std::string BuildWelcomeMotd(const TerminalDeviceInfo& info);
  static void Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                   const TerminalBuffer& buffer, VirtualKeyboard& keyboard, int scroll_offset,
                   TerminalLayout* out_layout);
};

}  // namespace recovery_ui::ui
