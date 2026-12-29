/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/terminal_page.h"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "recovery_ui/ui/scaffold.h"

namespace recovery_ui::ui {
namespace {

constexpr Color kTermSurfaceBg{8, 9, 12, 255};
constexpr Color kTermSurfaceBorder{44, 46, 56, 255};
constexpr Color kTermDefaultFg{230, 233, 242, 255};
constexpr Color kTermDimFg{140, 145, 162, 255};
constexpr Color kTermScrollThumb{116, 122, 146, 170};
constexpr Color kTermFabBg{42, 54, 76, 255};
constexpr Color kTermFabIcon{194, 231, 255, 255};

// Syntax highlighting colors (Catppuccin / uwuAOSP dark harmony).
constexpr Color kHlCmdValid{166, 227, 161, 255};    // Mint green
constexpr Color kHlCmdInvalid{243, 139, 168, 255};  // Soft coral red
constexpr Color kHlFlag{203, 166, 247, 255};        // Soft lavender
constexpr Color kHlPath{141, 227, 253, 255};        // Brand cyan
constexpr Color kHlString{249, 226, 175, 255};      // Warm yellow
constexpr Color kHlOperator{250, 179, 135, 255};    // Warm peach
constexpr Color kHlVar{137, 180, 250, 255};         // Soft blue
constexpr Color kHlComment{108, 112, 134, 255};     // Muted gray

// Curated uwuAOSP dark ANSI 16-color palette (soft Monet / Catppuccin-inspired).
constexpr std::array<Color, 16> kAnsiPalette = {{
    {40, 44, 56, 255},     // 0: Black
    {243, 139, 168, 255},  // 1: Red
    {166, 227, 161, 255},  // 2: Green
    {249, 226, 175, 255},  // 3: Yellow
    {137, 180, 250, 255},  // 4: Blue
    {203, 166, 247, 255},  // 5: Magenta
    {141, 227, 253, 255},  // 6: Cyan (uwuAOSP accent)
    {205, 214, 244, 255},  // 7: White
    {108, 112, 134, 255},  // 8: Bright Black
    {255, 160, 185, 255},  // 9: Bright Red
    {184, 240, 180, 255},  // 10: Bright Green
    {255, 238, 194, 255},  // 11: Bright Yellow
    {164, 200, 255, 255},  // 12: Bright Blue
    {221, 190, 255, 255},  // 13: Bright Magenta
    {172, 238, 255, 255},  // 14: Bright Cyan
    {245, 247, 255, 255},  // 15: Bright White
}};

Color Ansi256Color(int idx) {
  if (idx < 0) idx = 0;
  if (idx < 16) return kAnsiPalette[static_cast<size_t>(idx)];
  if (idx < 232) {
    const int n = idx - 16;
    const int r = (n / 36) % 6;
    const int g = (n / 6) % 6;
    const int b = n % 6;
    auto comp = [](int v) -> uint8_t { return v == 0 ? 0 : static_cast<uint8_t>(55 + v * 40); };
    return Color{comp(r), comp(g), comp(b), 255};
  }
  const uint8_t gray = static_cast<uint8_t>(8 + std::min(23, idx - 232) * 10);
  return Color{gray, gray, gray, 255};
}

void AppendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0x10FFFF) {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

bool SameColor(Color a, Color b) {
  return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

bool IsKnownCommand(const std::string& cmd) {
  if (cmd.empty()) return false;
  static const std::unordered_set<std::string> kBuiltins = {
      "cd",      "exit",     "export",  "unset",  "set",      "alias",   "unalias",
      "echo",    "printf",   "pwd",     "read",   "test",     "[",       "true",
      "false",   "return",   "break",   "shift",  "eval",     "exec",    "source",
      ".",       "type",     "which",   "umask",  "ulimit",   "kill",    "wait",
      "trap",    "jobs",     "fg",      "bg",     "clear",    "history", "help",
      "if",      "then",     "else",    "elif",   "fi",       "for",     "in",
      "do",      "done",     "while",   "until",  "case",     "esac",    "command",
      "builtin", "continue", "getprop", "setprop", "reboot",  "mount",   "umount",
      "ls",      "cat",      "cp",      "mv",     "rm",       "mkdir",   "chmod",
      "chown",   "dd",       "dmesg",   "grep",   "find",     "uname",   "id",
      "ps",      "df",       "free",    "sh",     "tar",      "unzip",   "adb",
  };
  if (kBuiltins.count(cmd) > 0) return true;

  static std::unordered_map<std::string, bool> cache;
  if (auto it = cache.find(cmd); it != cache.end()) return it->second;
  if (cache.size() >= 128) cache.clear();

  bool found = false;
  if (cmd.find('/') != std::string::npos) {
    found = (access(cmd.c_str(), X_OK) == 0);
  } else {
    const char* path_env = getenv("PATH");
    const std::string paths =
        (path_env && path_env[0] != '\0') ? std::string(path_env)
                                          : std::string("/system/bin:/sbin:/bin:/usr/bin");
    size_t start = 0;
    while (start <= paths.size()) {
      size_t sep = paths.find(':', start);
      if (sep == std::string::npos) sep = paths.size();
      if (sep > start) {
        std::string full = paths.substr(start, sep - start) + "/" + cmd;
        if (access(full.c_str(), X_OK) == 0) {
          found = true;
          break;
        }
      }
      if (sep == paths.size()) break;
      start = sep + 1;
    }
  }
  cache.emplace(cmd, found);
  return found;
}

// Computes zsh-syntax-highlighting-style foreground colors for commands typed after our prompt.
void ComputePromptHighlight(const TermLine& line, std::vector<Color>* out_fg,
                            std::vector<bool>* out_has) {
  out_fg->assign(line.size(), kTermDefaultFg);
  out_has->assign(line.size(), false);
  if (line.size() < 4 || line[0].cp != 0xE0B6) return;

  size_t last_cap = std::string::npos;
  for (size_t i = 0; i < line.size(); ++i) {
    if (line[i].cp == 0xE0B4) last_cap = i;
  }
  if (last_cap == std::string::npos || last_cap + 1 >= line.size()) return;

  size_t pos = last_cap + 1;
  auto paint = [&](size_t from, size_t to, Color c) {
    for (size_t k = from; k < to && k < line.size(); ++k) {
      if (!line[k].has_fg && !line[k].has_bg) {
        (*out_fg)[k] = c;
        (*out_has)[k] = true;
      }
    }
  };

  bool expect_cmd = true;
  while (pos < line.size()) {
    const uint32_t ch = line[pos].cp;
    if (ch == ' ' || ch == '\t') {
      ++pos;
      continue;
    }
    if (ch == '#') {
      paint(pos, line.size(), kHlComment);
      break;
    }
    if (ch == '\'' || ch == '"') {
      const uint32_t quote = ch;
      const size_t start = pos++;
      while (pos < line.size()) {
        if (quote == '"' && line[pos].cp == '\\' && pos + 1 < line.size()) {
          pos += 2;
          continue;
        }
        if (line[pos].cp == quote) {
          ++pos;
          break;
        }
        ++pos;
      }
      paint(start, pos, kHlString);
      expect_cmd = false;
      continue;
    }
    if (ch == '|' || ch == '&' || ch == ';' || ch == '>' || ch == '<') {
      const size_t start = pos++;
      if (pos < line.size() && (line[pos].cp == ch) && (ch == '|' || ch == '&' || ch == '>')) {
        ++pos;
      }
      paint(start, pos, kHlOperator);
      if (ch == '|' || ch == '&' || ch == ';') {
        expect_cmd = true;
      }
      continue;
    }

    const size_t start = pos;
    std::string tok;
    while (pos < line.size()) {
      const uint32_t c = line[pos].cp;
      if (c == ' ' || c == '\t' || c == '|' || c == '&' || c == ';' || c == '>' || c == '<' ||
          c == '\'' || c == '"') {
        break;
      }
      if (c < 128) tok.push_back(static_cast<char>(c));
      ++pos;
    }

    if (expect_cmd) {
      const size_t eq = tok.find('=');
      if (eq != std::string::npos && eq > 0 && tok.find('/') == std::string::npos) {
        paint(start, start + eq, kHlVar);
        paint(start + eq, start + eq + 1, kHlOperator);
      } else {
        paint(start, pos, IsKnownCommand(tok) ? kHlCmdValid : kHlCmdInvalid);
        expect_cmd = false;
      }
    } else {
      if (!tok.empty() && tok[0] == '-') {
        paint(start, pos, kHlFlag);
      } else if (!tok.empty() && tok[0] == '$') {
        paint(start, pos, kHlVar);
      } else if (tok.find('/') != std::string::npos || (!tok.empty() && tok[0] == '~')) {
        paint(start, pos, kHlPath);
      }
    }
  }
}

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

void DrawDownChevronCentered(Canvas& canvas, Rect bounds, int size_px, Color color) {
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
        const float d1 = SdSegment(x, y, 6.2f, 9.2f, 12.0f, 15.0f);
        const float d2 = SdSegment(x, y, 12.0f, 15.0f, 17.8f, 9.2f);
        const float d = std::min(d1, d2) - 1.2f;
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

}  // namespace

TerminalBuffer::TerminalBuffer(size_t max_lines) : max_lines_(std::max<size_t>(16, max_lines)) {
  lines_.emplace_back();
}

void TerminalBuffer::Clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  lines_.clear();
  lines_.emplace_back();
  cursor_col_ = 0;
  has_fg_ = false;
  has_bg_ = false;
  bold_ = false;
  dim_ = false;
  reverse_ = false;
  utf8_rem_ = 0;
}

void TerminalBuffer::HandleSgr() {
  std::vector<int> params;
  if (csi_params_.empty()) {
    params.push_back(0);
  } else {
    size_t start = 0;
    while (start <= csi_params_.size()) {
      size_t sep = csi_params_.find(';', start);
      if (sep == std::string::npos) sep = csi_params_.size();
      const std::string tok = csi_params_.substr(start, sep - start);
      params.push_back(tok.empty() ? 0 : std::atoi(tok.c_str()));
      if (sep == csi_params_.size()) break;
      start = sep + 1;
    }
  }

  for (size_t i = 0; i < params.size(); ++i) {
    const int p = params[i];
    if (p == 0) {
      has_fg_ = false;
      has_bg_ = false;
      bold_ = false;
      dim_ = false;
      reverse_ = false;
    } else if (p == 1) {
      bold_ = true;
    } else if (p == 2) {
      dim_ = true;
    } else if (p == 22) {
      bold_ = false;
      dim_ = false;
    } else if (p == 7) {
      reverse_ = true;
    } else if (p == 27) {
      reverse_ = false;
    } else if (p >= 30 && p <= 37) {
      cur_fg_ = kAnsiPalette[static_cast<size_t>((p - 30) + (bold_ ? 8 : 0))];
      has_fg_ = true;
    } else if (p == 39) {
      has_fg_ = false;
    } else if (p >= 40 && p <= 47) {
      cur_bg_ = kAnsiPalette[static_cast<size_t>(p - 40)];
      has_bg_ = true;
    } else if (p == 49) {
      has_bg_ = false;
    } else if (p >= 90 && p <= 97) {
      cur_fg_ = kAnsiPalette[static_cast<size_t>(p - 90 + 8)];
      has_fg_ = true;
    } else if (p >= 100 && p <= 107) {
      cur_bg_ = kAnsiPalette[static_cast<size_t>(p - 100 + 8)];
      has_bg_ = true;
    } else if ((p == 38 || p == 48) && i + 1 < params.size()) {
      const bool is_fg = (p == 38);
      const int mode = params[++i];
      if (mode == 5 && i + 1 < params.size()) {
        const Color c = Ansi256Color(params[++i]);
        if (is_fg) {
          cur_fg_ = c;
          has_fg_ = true;
        } else {
          cur_bg_ = c;
          has_bg_ = true;
        }
      } else if (mode == 2 && i + 3 < params.size()) {
        const uint8_t r = static_cast<uint8_t>(std::clamp(params[i + 1], 0, 255));
        const uint8_t g = static_cast<uint8_t>(std::clamp(params[i + 2], 0, 255));
        const uint8_t b = static_cast<uint8_t>(std::clamp(params[i + 3], 0, 255));
        i += 3;
        const Color c{r, g, b, 255};
        if (is_fg) {
          cur_fg_ = c;
          has_fg_ = true;
        } else {
          cur_bg_ = c;
          has_bg_ = true;
        }
      }
    }
  }
}

void TerminalBuffer::HandleCsi(char final_byte) {
  if (final_byte == 'm') {
    HandleSgr();
  } else if (final_byte == 'J') {
    if (csi_params_ == "2" || csi_params_ == "3") {
      lines_.clear();
      lines_.emplace_back();
      cursor_col_ = 0;
    }
  } else if (final_byte == 'K') {
    if (!lines_.empty() && cursor_col_ < lines_.back().size()) {
      lines_.back().resize(cursor_col_);
    }
  } else if (final_byte == 'H' || final_byte == 'f') {
    if (csi_params_.empty() || csi_params_ == "1;1") {
      cursor_col_ = 0;
    }
  } else if (final_byte == 'D') {
    const int n = csi_params_.empty() ? 1 : std::max(1, std::atoi(csi_params_.c_str()));
    cursor_col_ = (static_cast<size_t>(n) > cursor_col_) ? 0 : (cursor_col_ - n);
  } else if (final_byte == 'C') {
    const int n = csi_params_.empty() ? 1 : std::max(1, std::atoi(csi_params_.c_str()));
    if (!lines_.empty()) {
      cursor_col_ = std::min(lines_.back().size(), cursor_col_ + static_cast<size_t>(n));
    }
  }
}

void TerminalBuffer::PutCodepoint(uint32_t cp) {
  auto& line = lines_.back();
  if (cursor_col_ > line.size()) {
    line.resize(cursor_col_);
  }
  TermCell cell;
  cell.cp = cp;
  cell.bold = bold_;
  if (reverse_) {
    cell.fg = has_bg_ ? cur_bg_ : kTermSurfaceBg;
    cell.bg = has_fg_ ? cur_fg_ : kTermDefaultFg;
    cell.has_fg = true;
    cell.has_bg = true;
  } else {
    cell.fg = (dim_ && !has_fg_) ? kTermDimFg : cur_fg_;
    cell.bg = cur_bg_;
    cell.has_fg = has_fg_ || dim_;
    cell.has_bg = has_bg_;
  }
  if (cursor_col_ < line.size()) {
    line[cursor_col_] = cell;
  } else {
    line.push_back(cell);
  }
  ++cursor_col_;
}

void TerminalBuffer::Feed(const char* data, size_t len) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (lines_.empty()) lines_.emplace_back();

  for (size_t i = 0; i < len; ++i) {
    const unsigned char c = static_cast<unsigned char>(data[i]);

    if (state_ == ParseState::kEsc) {
      if (c == '[') {
        state_ = ParseState::kCsi;
        csi_params_.clear();
      } else if (c == ']') {
        state_ = ParseState::kOsc;
      } else {
        state_ = ParseState::kNormal;
      }
      continue;
    }

    if (state_ == ParseState::kCsi) {
      if (c >= 0x40 && c <= 0x7E) {
        HandleCsi(static_cast<char>(c));
        state_ = ParseState::kNormal;
      } else if (csi_params_.size() < 64) {
        csi_params_.push_back(static_cast<char>(c));
      }
      continue;
    }

    if (state_ == ParseState::kOsc) {
      if (c == '\x07' || c == '\\') {
        state_ = ParseState::kNormal;
      }
      continue;
    }

    if (utf8_rem_ > 0) {
      if ((c & 0xC0) == 0x80) {
        utf8_cp_ = (utf8_cp_ << 6) | (c & 0x3F);
        --utf8_rem_;
        if (utf8_rem_ == 0) {
          PutCodepoint(utf8_cp_);
        }
        continue;
      }
      utf8_rem_ = 0;
    }

    if (c == '\x1b') {
      state_ = ParseState::kEsc;
      continue;
    }

    if (c == '\r') {
      cursor_col_ = 0;
    } else if (c == '\n') {
      lines_.emplace_back();
      if (lines_.size() > max_lines_) {
        lines_.pop_front();
      }
      cursor_col_ = 0;
    } else if (c == '\b' || c == 0x7f) {
      if (cursor_col_ > 0) {
        --cursor_col_;
      }
    } else if (c == '\t') {
      const size_t spaces = 4 - (cursor_col_ % 4);
      for (size_t s = 0; s < spaces; ++s) {
        PutCodepoint(' ');
      }
    } else if (c >= 32 && c <= 126) {
      PutCodepoint(c);
    } else if (c >= 0xC2 && c <= 0xDF) {
      utf8_cp_ = c & 0x1F;
      utf8_rem_ = 1;
    } else if (c >= 0xE0 && c <= 0xEF) {
      utf8_cp_ = c & 0x0F;
      utf8_rem_ = 2;
    } else if (c >= 0xF0 && c <= 0xF4) {
      utf8_cp_ = c & 0x07;
      utf8_rem_ = 3;
    }
  }
}

std::vector<TermLine> TerminalBuffer::SnapshotLines() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::vector<TermLine>(lines_.begin(), lines_.end());
}

size_t TerminalBuffer::CursorCol() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return cursor_col_;
}

std::string TerminalPage::BuildWelcomeMotd(const TerminalDeviceInfo& info) {
  // Brand gradient stops & spacing synced with uwuTerminal2 TermuxBootstrapInstaller.kt.
  static constexpr std::array<std::array<int, 3>, 7> kStops = {{
      {141, 227, 253},
      {146, 216, 252},
      {151, 206, 251},
      {155, 195, 251},
      {166, 203, 252},
      {177, 211, 252},
      {188, 219, 253},
  }};
  const std::string brand = "uwuTerminal";
  std::string gradient_brand;
  const int last_idx = static_cast<int>(brand.size()) - 1;
  const int max_stop = static_cast<int>(kStops.size()) - 1;
  for (size_t i = 0; i < brand.size(); ++i) {
    const float pos = static_cast<float>(i) / static_cast<float>(last_idx) * max_stop;
    const int low = std::clamp(static_cast<int>(pos), 0, max_stop);
    const int high = std::min(low + 1, max_stop);
    const float frac = pos - static_cast<float>(low);
    const int r = static_cast<int>(std::lround(
        kStops[low][0] + (kStops[high][0] - kStops[low][0]) * frac));
    const int g = static_cast<int>(std::lround(
        kStops[low][1] + (kStops[high][1] - kStops[low][1]) * frac));
    const int b = static_cast<int>(std::lround(
        kStops[low][2] + (kStops[high][2] - kStops[low][2]) * frac));
    gradient_brand += "\x1b[1;38;2;" + std::to_string(r) + ";" + std::to_string(g) + ";" +
                      std::to_string(b) + "m";
    gradient_brand.push_back(brand[i]);
  }

  const std::string device = info.device.empty() ? "unknown" : info.device;
  const std::string arch = info.arch.empty() ? "aarch64" : info.arch;
  const std::string kernel = info.kernel.empty() ? "Linux" : info.kernel;

  std::string out;
  out += "\r\n";
  out += "  \x1b[1;38;2;255;255;255mWelcome to " + gradient_brand +
         "\x1b[1;38;2;255;255;255m!\x1b[0m\r\n";
  out += "\r\n";
  out += "  \x1b[2mDevice   \x1b[0m\x1b[1;38;2;245;247;255m" + device +
         "\x1b[0m \x1b[38;2;203;166;247m(" + arch + ")\x1b[0m\r\n";
  if (!info.slot.empty()) {
    out += "  \x1b[2mSlot     \x1b[0m\x1b[1;38;2;137;180;250m" + info.slot + "\x1b[0m\r\n";
  } else {
    out += "  \x1b[2mSlot     single\x1b[0m\r\n";
  }
  out += "  \x1b[2mKernel   \x1b[0m\x1b[38;2;166;227;161m" + kernel + "\x1b[0m\r\n";
  out += "  \x1b[2mMode     \x1b[0m\x1b[38;2;141;227;253mRecovery Shell\x1b[0m "
         "\x1b[38;2;243;139;168m(root)\x1b[0m\r\n";
  out += "\r\n";
  return out;
}

void TerminalPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                        const TerminalBuffer& buffer, VirtualKeyboard& keyboard, int scroll_offset,
                        TerminalLayout* out_layout) {
  canvas.Clear(theme.bg);

  Rect back_bounds{};
  const int top_bar_bottom = Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y,
                                                  /*show_back=*/true, /*back_focused=*/false,
                                                  &back_bounds);

  // Compact "Terminal" title inline with the top bar to maximize terminal output height.
  const int title_px = canvas.Dp(18);
  canvas.DrawTextCenteredY("Terminal", back_bounds.Right() + canvas.Dp(12), back_bounds.y,
                           back_bounds.h, title_px, text::Typeface::kGoogleSansFlex,
                           text::Weight::kBold, theme.brand_title_white);

  const Rect content_frame = canvas.ContentFrame(margin_x, 1080.0f, 12.0f);
  const int bottom_safe = std::max(margin_y / 3, canvas.Dp(8));
  const int kb_h = canvas.IsLandscape()
                       ? std::clamp((canvas.Height() * 40) / 100, canvas.Dp(225), canvas.Dp(290))
                       : std::clamp((canvas.Height() * 40) / 100, canvas.Dp(265), canvas.Dp(355));
  const Rect kb_frame =
      canvas.IsTablet() ? canvas.ContentFrame(margin_x, 860.0f, 0.0f) : Rect{0, 0, canvas.Width(), canvas.Height()};
  const Rect kb_rect{kb_frame.x, canvas.Height() - kb_h - bottom_safe, kb_frame.w,
                     kb_h + bottom_safe};

  const int out_top = top_bar_bottom + canvas.Dp(12);
  const int out_bot = kb_rect.y - canvas.Dp(8);
  const Rect out_rect{content_frame.x, out_top, content_frame.w, std::max(1, out_bot - out_top)};
  const CornerRadii out_radii = CornerRadii::Uniform(canvas.Dp(18));

  canvas.FillRoundedRect(out_rect, out_radii, kTermSurfaceBg);
  canvas.StrokeRoundedRect(out_rect, out_radii, std::max(1, canvas.Dp(1)), kTermSurfaceBorder);

  const int inner_pad_x = canvas.Dp(12);
  const int inner_pad_y = canvas.Dp(10);
  const int scrollbar_reserve = canvas.Dp(6);
  const Rect text_area{out_rect.x + inner_pad_x, out_rect.y + inner_pad_y,
                       std::max(1, out_rect.w - 2 * inner_pad_x - scrollbar_reserve),
                       std::max(1, out_rect.h - 2 * inner_pad_y)};

  const int text_px = canvas.Dp(11);
  const int line_h =
      canvas.TextLineHeight(text_px, text::Typeface::kJetBrainsMono, text::Weight::kRegular);
  const int row_step = line_h + canvas.Dp(3);
  const int visible_rows = std::max(1, text_area.h / row_step);
  const int cell_w = std::max(1, canvas.MeasureText("M", text_px, text::Typeface::kJetBrainsMono,
                                                    text::Weight::kRegular));
  const int visible_cols = std::max(16, text_area.w / cell_w);

  // Wrap logical cell lines to fixed monospace column width.
  const auto raw_lines = buffer.SnapshotLines();
  struct WrappedSlice {
    size_t line_idx;
    size_t start;
    size_t count;
  };
  std::vector<WrappedSlice> wrapped;
  wrapped.reserve(raw_lines.size());
  for (size_t li = 0; li < raw_lines.size(); ++li) {
    const auto& line = raw_lines[li];
    if (line.empty()) {
      wrapped.push_back({li, 0, 0});
      continue;
    }
    const size_t cols = static_cast<size_t>(visible_cols);
    for (size_t pos = 0; pos < line.size(); pos += cols) {
      wrapped.push_back({li, pos, std::min(cols, line.size() - pos)});
    }
  }

  const int total = static_cast<int>(wrapped.size());
  const int max_scroll = std::max(0, total - visible_rows);
  const int clamped_scroll = std::clamp(scroll_offset, 0, max_scroll);
  const int end_idx = total - clamped_scroll;
  const int start_idx = std::max(0, end_idx - visible_rows);

  canvas.PushClip(text_area);
  int y = text_area.y;
  size_t hl_cached_line = static_cast<size_t>(-1);
  std::vector<Color> hl_fg;
  std::vector<bool> hl_has;

  for (int i = start_idx; i < end_idx; ++i) {
    const auto& slice = wrapped[static_cast<size_t>(i)];
    const auto& line = raw_lines[slice.line_idx];
    if (hl_cached_line != slice.line_idx) {
      ComputePromptHighlight(line, &hl_fg, &hl_has);
      hl_cached_line = slice.line_idx;
    }

    // 1. Draw contiguous background runs first so Powerline badges join seamlessly.
    size_t c = 0;
    while (c < slice.count) {
      const auto& cell = line[slice.start + c];
      if (!cell.has_bg) {
        ++c;
        continue;
      }
      size_t run_end = c + 1;
      while (run_end < slice.count && line[slice.start + run_end].has_bg &&
             SameColor(line[slice.start + run_end].bg, cell.bg)) {
        ++run_end;
      }
      const int rx = text_area.x + static_cast<int>(c) * cell_w;
      const int rw = static_cast<int>(run_end - c) * cell_w;
      canvas.FillRect(Rect{rx, y, rw, line_h}, cell.bg);
      c = run_end;
    }

    // 2. Draw contiguous foreground text runs in JetBrainsMono (Regular or Bold).
    auto resolve_fg = [&](size_t idx) -> Color {
      const auto& cell = line[idx];
      if (cell.has_fg) return cell.fg;
      if (idx < hl_has.size() && hl_has[idx]) return hl_fg[idx];
      return kTermDefaultFg;
    };

    c = 0;
    while (c < slice.count) {
      const size_t first_idx = slice.start + c;
      const Color fg = resolve_fg(first_idx);
      const bool run_bold = line[first_idx].bold;
      std::string run_utf8;
      size_t run_start = c;
      while (c < slice.count) {
        const size_t cur_idx = slice.start + c;
        if (!SameColor(resolve_fg(cur_idx), fg) || line[cur_idx].bold != run_bold) break;
        AppendUtf8(run_utf8, line[cur_idx].cp);
        ++c;
      }
      if (!run_utf8.empty()) {
        const int rx = text_area.x + static_cast<int>(run_start) * cell_w;
        canvas.DrawText(run_utf8, rx, y, text_px, text::Typeface::kJetBrainsMono,
                        run_bold ? text::Weight::kBold : text::Weight::kRegular, fg);
      }
    }

    // 3. Draw sharp block cursor matching uwuTerminal at exact cursor column on active line.
    if (clamped_scroll == 0 && slice.line_idx + 1 == raw_lines.size()) {
      const size_t cur_col = buffer.CursorCol();
      const size_t cols = static_cast<size_t>(visible_cols);
      const bool on_this_slice =
          (cur_col >= slice.start && cur_col < slice.start + cols) ||
          (i == total - 1 && cur_col >= slice.start);
      if (on_this_slice) {
        const size_t local_col = std::min(cols - 1, cur_col - slice.start);
        const int cx = text_area.x + static_cast<int>(local_col) * cell_w;
        const Rect cursor_rect{cx, y, cell_w, line_h};
        canvas.FillRect(cursor_rect, theme.brand_accent);
      }
    }
    y += row_step;
  }
  canvas.PopClip();

  // Slim translucent right-edge scrollbar when output exceeds viewport height.
  if (total > visible_rows) {
    const int track_top = out_rect.y + canvas.Dp(14);
    const int track_h = std::max(canvas.Dp(24), out_rect.h - canvas.Dp(28));
    const int thumb_w = std::max(2, canvas.Dp(3));
    const int thumb_x = out_rect.Right() - canvas.Dp(5) - thumb_w;
    const int thumb_h =
        std::clamp((track_h * visible_rows) / total, canvas.Dp(24), track_h);
    const float scroll_frac =
        (max_scroll > 0) ? (1.0f - static_cast<float>(clamped_scroll) / max_scroll) : 1.0f;
    const int thumb_y = track_top + static_cast<int>((track_h - thumb_h) * scroll_frac);
    canvas.FillRoundedRect(Rect{thumb_x, thumb_y, thumb_w, thumb_h},
                           CornerRadii::Uniform(thumb_w / 2), kTermScrollThumb);
  }

  // Standard Android M3 FloatingActionButton (squircle) to jump back to bottom when scrolled up.
  Rect scroll_bottom_bounds{};
  if (clamped_scroll > 0) {
    const int fab_size = canvas.Dp(48);
    const int fab_r = canvas.Dp(16);
    scroll_bottom_bounds = Rect{out_rect.Right() - fab_size - canvas.Dp(14),
                                out_rect.Bottom() - fab_size - canvas.Dp(14), fab_size, fab_size};
    canvas.FillRoundedRect(scroll_bottom_bounds, CornerRadii::Uniform(fab_r), kTermFabBg);
    DrawDownChevronCentered(canvas, scroll_bottom_bounds, canvas.Dp(24), kTermFabIcon);
  }

  // Draw Gboard-style virtual keyboard + uwuTerminal 2-row accessory bar at the bottom.
  keyboard.Draw(canvas, theme, kb_rect);

  if (out_layout) {
    out_layout->back_bounds = back_bounds;
    out_layout->output_bounds = out_rect;
    out_layout->keyboard_bounds = kb_rect;
    out_layout->scroll_bottom_bounds = scroll_bottom_bounds;
    out_layout->visible_rows = visible_rows;
    out_layout->visible_cols = visible_cols;
    out_layout->max_scroll = max_scroll;
  }
}

}  // namespace recovery_ui::ui
