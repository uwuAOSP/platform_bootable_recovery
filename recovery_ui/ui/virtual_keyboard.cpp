/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/virtual_keyboard.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace recovery_ui::ui {
namespace {

enum class KbIcon {
  kNone,
  kShiftOff,
  kShiftOn,
  kShiftCaps,
  kBackspace,
  kEnter,
  kChevronUp,
  kChevronDown,
  kChevronLeft,
  kChevronRight,
};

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

// Signed distance to a closed polygon (negative inside, positive outside).
template <size_t N>
float SdPolygon(float px, float py, const std::array<std::pair<float, float>, N>& pts) {
  float min_d = 1e9f;
  bool inside = false;
  for (size_t i = 0, j = N - 1; i < N; j = i++) {
    const float ax = pts[j].first;
    const float ay = pts[j].second;
    const float bx = pts[i].first;
    const float by = pts[i].second;
    min_d = std::min(min_d, SdSegment(px, py, ax, ay, bx, by));
    if (((ay > py) != (by > py)) && (px < (bx - ax) * (py - ay) / (by - ay) + ax)) {
      inside = !inside;
    }
  }
  return inside ? -min_d : min_d;
}

float EvalKbIconSdf(KbIcon icon, float x, float y) {
  constexpr float kStroke = 0.95f;
  switch (icon) {
    case KbIcon::kShiftOff:
    case KbIcon::kShiftOn:
    case KbIcon::kShiftCaps: {
      const float base_y = (icon == KbIcon::kShiftCaps) ? 16.8f : 18.8f;
      const std::array<std::pair<float, float>, 7> arrow = {{
          {12.0f, 3.8f},
          {19.8f, 12.2f},
          {15.4f, 12.2f},
          {15.4f, base_y},
          {8.6f, base_y},
          {8.6f, 12.2f},
          {4.2f, 12.2f},
      }};
      const float poly = SdPolygon(x, y, arrow);
      if (icon == KbIcon::kShiftOff) {
        return std::fabs(poly) - kStroke;
      }
      float d = poly - 0.35f;
      if (icon == KbIcon::kShiftCaps) {
        d = std::min(d, SdSegment(x, y, 8.2f, 20.5f, 15.8f, 20.5f) - kStroke);
      }
      return d;
    }

    case KbIcon::kBackspace: {
      const std::array<std::pair<float, float>, 5> box = {{
          {2.6f, 12.0f},
          {7.4f, 5.6f},
          {20.6f, 5.6f},
          {20.6f, 18.4f},
          {7.4f, 18.4f},
      }};
      float d = std::fabs(SdPolygon(x, y, box)) - kStroke;
      d = std::min(d, SdSegment(x, y, 11.2f, 9.2f, 16.8f, 14.8f) - kStroke);
      d = std::min(d, SdSegment(x, y, 16.8f, 9.2f, 11.2f, 14.8f) - kStroke);
      return d;
    }

    case KbIcon::kEnter: {
      float d = SdSegment(x, y, 19.2f, 6.2f, 19.2f, 13.6f) - kStroke;
      d = std::min(d, SdSegment(x, y, 19.2f, 13.6f, 5.2f, 13.6f) - kStroke);
      d = std::min(d, SdSegment(x, y, 5.2f, 13.6f, 9.8f, 9.0f) - kStroke);
      d = std::min(d, SdSegment(x, y, 5.2f, 13.6f, 9.8f, 18.2f) - kStroke);
      return d;
    }

    case KbIcon::kChevronUp: {
      const float d1 = SdSegment(x, y, 6.8f, 14.6f, 12.0f, 9.4f);
      const float d2 = SdSegment(x, y, 12.0f, 9.4f, 17.2f, 14.6f);
      return std::min(d1, d2) - 1.15f;
    }
    case KbIcon::kChevronDown: {
      const float d1 = SdSegment(x, y, 6.8f, 9.4f, 12.0f, 14.6f);
      const float d2 = SdSegment(x, y, 12.0f, 14.6f, 17.2f, 9.4f);
      return std::min(d1, d2) - 1.15f;
    }
    case KbIcon::kChevronLeft: {
      const float d1 = SdSegment(x, y, 14.6f, 6.8f, 9.4f, 12.0f);
      const float d2 = SdSegment(x, y, 9.4f, 12.0f, 14.6f, 17.2f);
      return std::min(d1, d2) - 1.15f;
    }
    case KbIcon::kChevronRight: {
      const float d1 = SdSegment(x, y, 9.4f, 6.8f, 14.6f, 12.0f);
      const float d2 = SdSegment(x, y, 14.6f, 12.0f, 9.4f, 17.2f);
      return std::min(d1, d2) - 1.15f;
    }
    case KbIcon::kNone:
      return 1e9f;
  }
  return 1e9f;
}

void DrawKbIconCentered(Canvas& canvas, KbIcon icon, Rect bounds, int size_px, Color color) {
  if (icon == KbIcon::kNone || size_px <= 0 || bounds.Empty()) return;
  static std::unordered_map<uint64_t, std::vector<uint8_t>> cache;
  const uint64_t key =
      (static_cast<uint64_t>(static_cast<int>(icon)) << 32) | static_cast<uint32_t>(size_px);
  auto it = cache.find(key);
  if (it == cache.end()) {
    std::vector<uint8_t> mask(static_cast<size_t>(size_px) * size_px, 0);
    const float scale = 24.0f / static_cast<float>(size_px);
    const float aa = scale * 0.75f;
    for (int py = 0; py < size_px; ++py) {
      const float y = (static_cast<float>(py) + 0.5f) * scale;
      for (int px = 0; px < size_px; ++px) {
        const float x = (static_cast<float>(px) + 0.5f) * scale;
        const float d = EvalKbIconSdf(icon, x, y);
        const float cov = std::clamp(0.5f - d / (2.0f * aa), 0.0f, 1.0f);
        mask[static_cast<size_t>(py) * size_px + px] =
            static_cast<uint8_t>(std::lround(cov * 255.0f));
      }
    }
    it = cache.emplace(key, std::move(mask)).first;
  }
  const int ox = bounds.x + (bounds.w - size_px) / 2;
  const int oy = bounds.y + (bounds.h - size_px) / 2;
  canvas.DrawAlphaMask(it->second.data(), size_px, size_px, ox, oy, color);
}

struct KeySpec {
  const char* label;
  const char* payload;
  float weight = 1.0f;
  int kind = 0;  // 0=Text, 1=Shift, 2=Backspace, 3=Enter, 4=Space, 5=Symbols, 6=SymbolsExt, 7=Ctrl, 8=Alt, 9=Raw
};

// Gboard OLED Dark + uwuTerminal accessory bar palette.
constexpr Color kKbDockBg{0, 0, 0, 255};
constexpr Color kKbKeyBg{28, 29, 32, 255};
constexpr Color kKbFuncBg{61, 64, 82, 255};
constexpr Color kKbActiveBg{106, 118, 168, 255};
// uwuTerminal 2-row accessory key colors.
constexpr Color kTermBarBg{14, 15, 18, 255};
constexpr Color kTermModBg{68, 71, 90, 255};
constexpr Color kTermNavBg{37, 39, 44, 255};
constexpr Color kTermArrowBg{184, 169, 201, 255};
constexpr Color kTermArrowFg{34, 32, 42, 255};

std::string UppercaseAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return s;
}

}  // namespace

void VirtualKeyboard::ResetModifiers() {
  shift_ = ShiftState::kOff;
  ctrl_latched_ = false;
  alt_latched_ = false;
}

void VirtualKeyboard::Draw(Canvas& canvas, const Theme& theme, Rect bounds,
                           bool show_terminal_bar) {
  keys_.clear();
  if (bounds.Empty()) return;

  // Pure OLED black Gboard dock surface.
  canvas.FillRect(bounds, kKbDockBg);

  const int pad_x = canvas.Dp(5);
  const int pad_top = canvas.Dp(6);
  const int pad_bot = canvas.Dp(18);
  const int h_gap = canvas.Dp(5);
  const int v_gap = canvas.Dp(8);
  const int tool_gap = canvas.Dp(6);
  const int section_gap = canvas.Dp(10);

  const int usable_w = bounds.w - 2 * pad_x;
  const int usable_h = bounds.h - pad_top - pad_bot;

  // Optional 2-row uwuTerminal accessory key bar + 4 Gboard key rows.
  const int tool_row_h = show_terminal_bar ? std::max(canvas.Dp(30), (usable_h * 11) / 100) : 0;
  const int tool_block_h = show_terminal_bar ? (2 * tool_row_h + tool_gap) : 0;
  const int rows_area_h =
      std::max(1, usable_h - (show_terminal_bar ? (tool_block_h + section_gap) : 0));
  const int row_h = std::max(canvas.Dp(38), (rows_area_h - 3 * v_gap) / 4);
  const int key_r = canvas.Dp(8);
  const int tool_r = canvas.Dp(9);

  int y = bounds.y + pad_top;
  if (show_terminal_bar) {
    // Subtle dark container behind the 2-row uwuTerminal accessory bar.
    canvas.FillRect(Rect{bounds.x, bounds.y, bounds.w, pad_top + tool_block_h + canvas.Dp(5)},
                    kTermBarBg);

    enum class ToolStyle { kMod, kNav, kArrow };
    struct ToolSpec {
      const char* label;
      const char* payload;
      KeyKind kind;
      ToolStyle style;
    };
    const std::array<std::array<ToolSpec, 7>, 2> tool_rows = {{
        {{
            {"ESC", "\x1b", KeyKind::kRawBytes, ToolStyle::kMod},
            {"TAB", "\t", KeyKind::kRawBytes, ToolStyle::kMod},
            {"HOME", "\x1b[H", KeyKind::kRawBytes, ToolStyle::kNav},
            {"PGUP", "\x1b[5~", KeyKind::kRawBytes, ToolStyle::kNav},
            {"/", "/", KeyKind::kText, ToolStyle::kNav},
            {"^", "\x1b[A", KeyKind::kRawBytes, ToolStyle::kArrow},
            {"CLR", "\x0c", KeyKind::kRawBytes, ToolStyle::kMod},
        }},
        {{
            {"CTRL", "", KeyKind::kToggleCtrl, ToolStyle::kMod},
            {"ALT", "", KeyKind::kToggleAlt, ToolStyle::kMod},
            {"END", "\x1b[F", KeyKind::kRawBytes, ToolStyle::kNav},
            {"PGDN", "\x1b[6~", KeyKind::kRawBytes, ToolStyle::kNav},
            {"<", "\x1b[D", KeyKind::kRawBytes, ToolStyle::kArrow},
            {"v", "\x1b[B", KeyKind::kRawBytes, ToolStyle::kArrow},
            {">", "\x1b[C", KeyKind::kRawBytes, ToolStyle::kArrow},
        }},
    }};

    const int tool_cols = 7;
    const int tool_w = (usable_w - (tool_cols - 1) * tool_gap) / tool_cols;
    for (int row_idx = 0; row_idx < 2; ++row_idx) {
      int tx = bounds.x + pad_x;
      for (int col = 0; col < tool_cols; ++col) {
        const auto& t = tool_rows[static_cast<size_t>(row_idx)][static_cast<size_t>(col)];
        const int w = (col == tool_cols - 1) ? (bounds.x + pad_x + usable_w - tx) : tool_w;
        const Rect r{tx, y, w, tool_row_h};
        const bool active = (t.kind == KeyKind::kToggleCtrl && ctrl_latched_) ||
                            (t.kind == KeyKind::kToggleAlt && alt_latched_);

        Color bg = kTermNavBg;
        Color fg = theme.brand_title_white;
        if (active) {
          bg = kKbActiveBg;
        } else if (t.style == ToolStyle::kMod) {
          bg = kTermModBg;
        } else if (t.style == ToolStyle::kArrow) {
          bg = kTermArrowBg;
          fg = kTermArrowFg;
        }

        canvas.FillRoundedRect(r, CornerRadii::Uniform(tool_r), bg);
        if (t.style == ToolStyle::kArrow) {
          KbIcon icon = KbIcon::kNone;
          if (std::strcmp(t.label, "^") == 0) icon = KbIcon::kChevronUp;
          else if (std::strcmp(t.label, "v") == 0) icon = KbIcon::kChevronDown;
          else if (std::strcmp(t.label, "<") == 0) icon = KbIcon::kChevronLeft;
          else if (std::strcmp(t.label, ">") == 0) icon = KbIcon::kChevronRight;
          DrawKbIconCentered(canvas, icon, r, canvas.Dp(20), fg);
        } else {
          const bool is_symbol = (std::strlen(t.label) == 1);
          const int px = canvas.Dp(is_symbol ? 15 : 11);
          const int tw = canvas.MeasureText(t.label, px, text::Typeface::kGoogleSansFlex,
                                            text::Weight::kBold);
          canvas.DrawTextCenteredY(t.label, r.x + (r.w - tw) / 2, r.y, r.h, px,
                                   text::Typeface::kGoogleSansFlex, text::Weight::kBold, fg);
        }
        keys_.push_back(KeyButton{r, t.kind, t.label, t.payload});
        tx += w + tool_gap;
      }
      y += tool_row_h + (row_idx == 0 ? tool_gap : section_gap);
    }
  }

  // Baseline-consistent vertical centering for single-character keys so descenders (q, y, p, g, j)
  // align cleanly on the same baseline as all other letters just like Gboard.
  const int letter_px = canvas.Dp(20);
  const int letter_lh =
      canvas.TextLineHeight(letter_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);

  auto draw_row = [&](const std::vector<KeySpec>& row, int inset_x) {
    float total_weight = 0.0f;
    for (const auto& k : row) total_weight += k.weight;
    const int row_x = bounds.x + pad_x + inset_x;
    const int row_w = usable_w - 2 * inset_x;
    const int gaps_w = static_cast<int>(row.size() - 1) * h_gap;
    const float unit_w = static_cast<float>(row_w - gaps_w) / total_weight;

    int x = row_x;
    for (size_t i = 0; i < row.size(); ++i) {
      const auto& spec = row[i];
      const int w = (i + 1 == row.size())
                        ? (row_x + row_w - x)
                        : std::max(1, static_cast<int>(std::lround(spec.weight * unit_w)));
      const Rect r{x, y, w, row_h};
      const KeyKind kind = static_cast<KeyKind>(spec.kind);

      const bool is_bottom_punct =
          (row.size() == 5 && kind == KeyKind::kText &&
           (std::strcmp(spec.label, ",") == 0 || std::strcmp(spec.label, ".") == 0 ||
            std::strcmp(spec.label, "<") == 0 || std::strcmp(spec.label, ">") == 0));

      Color bg = kKbKeyBg;
      Color fg = theme.brand_title_white;
      CornerRadii radii = CornerRadii::Uniform(key_r);

      if (kind == KeyKind::kShift) {
        bg = (shift_ != ShiftState::kOff) ? kKbActiveBg : kKbFuncBg;
      } else if (kind == KeyKind::kBackspace || kind == KeyKind::kToggleSymbolsExt ||
                 is_bottom_punct) {
        bg = kKbFuncBg;
      } else if (kind == KeyKind::kToggleSymbols || kind == KeyKind::kEnter) {
        bg = kKbFuncBg;
        radii = CornerRadii::Uniform(row_h / 2);
      } else if (kind == KeyKind::kSpace) {
        bg = kKbKeyBg;
        fg = theme.text_secondary;
      }

      canvas.FillRoundedRect(r, radii, bg);

      if (kind == KeyKind::kBackspace) {
        DrawKbIconCentered(canvas, KbIcon::kBackspace, r, canvas.Dp(22), fg);
      } else if (kind == KeyKind::kShift) {
        const KbIcon icon = (shift_ == ShiftState::kCaps)
                                ? KbIcon::kShiftCaps
                                : (shift_ == ShiftState::kOnce ? KbIcon::kShiftOn
                                                               : KbIcon::kShiftOff);
        DrawKbIconCentered(canvas, icon, r, canvas.Dp(22), fg);
      } else if (kind == KeyKind::kEnter) {
        DrawKbIconCentered(canvas, KbIcon::kEnter, r, canvas.Dp(22), fg);
      } else {
        std::string label = spec.label;
        if (kind == KeyKind::kText && layer_ == KeyboardLayer::kAlpha &&
            shift_ != ShiftState::kOff) {
          label = UppercaseAscii(label);
        }

        const bool is_single_char = (kind == KeyKind::kText && label.size() == 1);
        if (is_single_char) {
          const int tw = canvas.MeasureText(label, letter_px, text::Typeface::kGoogleSansFlex,
                                            text::Weight::kRegular);
          const int ly = r.y + (r.h - letter_lh) / 2;
          canvas.DrawText(label, r.x + (r.w - tw) / 2, ly, letter_px,
                          text::Typeface::kGoogleSansFlex, text::Weight::kRegular, fg);
        } else {
          const int px = canvas.Dp(kind == KeyKind::kSpace ? 12 : 13);
          const text::Weight weight =
              (kind == KeyKind::kSpace) ? text::Weight::kRegular : text::Weight::kBold;
          const int tw = canvas.MeasureText(label, px, text::Typeface::kGoogleSansFlex, weight);
          canvas.DrawTextCenteredY(label, r.x + (r.w - tw) / 2, r.y, r.h, px,
                                   text::Typeface::kGoogleSansFlex, weight, fg);
        }
      }

      keys_.push_back(KeyButton{r, kind, spec.label, spec.payload});
      x += w + h_gap;
    }
    y += row_h + v_gap;
  };

  if (layer_ == KeyboardLayer::kAlpha) {
    draw_row({{"q", "q"}, {"w", "w"}, {"e", "e"}, {"r", "r"}, {"t", "t"},
              {"y", "y"}, {"u", "u"}, {"i", "i"}, {"o", "o"}, {"p", "p"}},
             0);
    // Gboard indents the 9-key home row by half a key width.
    const int half_key = (usable_w - 9 * h_gap) / 20;
    draw_row({{"a", "a"}, {"s", "s"}, {"d", "d"}, {"f", "f"}, {"g", "g"},
              {"h", "h"}, {"j", "j"}, {"k", "k"}, {"l", "l"}},
             half_key);
    draw_row({{"SHF", "", 1.5f, 1},
              {"z", "z"}, {"x", "x"}, {"c", "c"}, {"v", "v"},
              {"b", "b"}, {"n", "n"}, {"m", "m"},
              {"DEL", "", 1.5f, 2}},
             0);
    draw_row({{"?123", "", 1.5f, 5},
              {",", ",", 1.0f, 0},
              {"uwuRecovery", " ", 4.5f, 4},
              {".", ".", 1.0f, 0},
              {"Enter", "\r", 1.7f, 3}},
             0);
  } else if (layer_ == KeyboardLayer::kSymbols) {
    draw_row({{"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"5", "5"},
              {"6", "6"}, {"7", "7"}, {"8", "8"}, {"9", "9"}, {"0", "0"}},
             0);
    draw_row({{"@", "@"}, {"#", "#"}, {"$", "$"}, {"_", "_"}, {"&", "&"},
              {"-", "-"}, {"+", "+"}, {"(", "("}, {")", ")"}, {"/", "/"}},
             0);
    draw_row({{"=\\<", "", 1.5f, 6},
              {"*", "*"}, {"\"", "\""}, {"'", "'"}, {":", ":"}, {";", ";"}, {"!", "!"}, {"?", "?"},
              {"DEL", "", 1.5f, 2}},
             0);
    draw_row({{"ABC", "", 1.5f, 5},
              {",", ",", 1.0f, 0},
              {"uwuRecovery", " ", 4.5f, 4},
              {".", ".", 1.0f, 0},
              {"Enter", "\r", 1.7f, 3}},
             0);
  } else {
    draw_row({{"~", "~"}, {"`", "`"}, {"|", "|"}, {"^", "^"}, {"%", "%"},
              {"=", "="}, {"{", "{"}, {"}", "}"}, {"[", "["}, {"]", "]"}},
             0);
    draw_row({{"<", "<"}, {">", ">"}, {"\\", "\\"}, {"/", "/"}, {"_", "_"},
              {"-", "-"}, {"+", "+"}, {"$", "$"}, {"#", "#"}, {"@", "@"}},
             0);
    draw_row({{"?123", "", 1.5f, 6},
              {"*", "*"}, {"&", "&"}, {"\"", "\""}, {"'", "'"}, {":", ":"}, {";", ";"}, {"!", "!"},
              {"DEL", "", 1.5f, 2}},
             0);
    draw_row({{"ABC", "", 1.5f, 5},
              {"<", "<", 1.0f, 0},
              {"uwuRecovery", " ", 4.5f, 4},
              {">", ">", 1.0f, 0},
              {"Enter", "\r", 1.7f, 3}},
             0);
  }
}

KeyHitResult VirtualKeyboard::HandleTap(int x, int y) {
  for (const auto& key : keys_) {
    if (!key.bounds.Contains(x, y)) continue;

    KeyHitResult res;
    res.consumed = true;
    switch (key.kind) {
      case KeyKind::kShift:
        if (shift_ == ShiftState::kOff) shift_ = ShiftState::kOnce;
        else if (shift_ == ShiftState::kOnce) shift_ = ShiftState::kCaps;
        else shift_ = ShiftState::kOff;
        res.needs_redraw = true;
        return res;

      case KeyKind::kToggleSymbols:
        layer_ = (layer_ == KeyboardLayer::kAlpha) ? KeyboardLayer::kSymbols
                                                   : KeyboardLayer::kAlpha;
        shift_ = ShiftState::kOff;
        res.needs_redraw = true;
        return res;

      case KeyKind::kToggleSymbolsExt:
        layer_ = (layer_ == KeyboardLayer::kSymbolsExt) ? KeyboardLayer::kSymbols
                                                        : KeyboardLayer::kSymbolsExt;
        res.needs_redraw = true;
        return res;

      case KeyKind::kToggleCtrl:
        ctrl_latched_ = !ctrl_latched_;
        res.needs_redraw = true;
        return res;

      case KeyKind::kToggleAlt:
        alt_latched_ = !alt_latched_;
        res.needs_redraw = true;
        return res;

      case KeyKind::kBackspace:
        res.bytes = "\x7f";
        return res;

      case KeyKind::kEnter:
        res.bytes = "\r";
        return res;

      case KeyKind::kSpace:
        res.bytes = " ";
        return res;

      case KeyKind::kRawBytes:
        res.bytes = key.payload;
        return res;

      case KeyKind::kText: {
        std::string out = key.payload;
        if (ctrl_latched_ && out.size() == 1) {
          const unsigned char ch = static_cast<unsigned char>(std::toupper(out[0]));
          if (ch >= '@' && ch <= '_') {
            out[0] = static_cast<char>(ch - '@');
          }
          ctrl_latched_ = false;
          res.needs_redraw = true;
        } else if (layer_ == KeyboardLayer::kAlpha && shift_ != ShiftState::kOff) {
          out = UppercaseAscii(out);
          if (shift_ == ShiftState::kOnce) {
            shift_ = ShiftState::kOff;
            res.needs_redraw = true;
          }
        }
        if (alt_latched_) {
          out.insert(out.begin(), '\x1b');
          alt_latched_ = false;
          res.needs_redraw = true;
        }
        res.bytes = std::move(out);
        return res;
      }
    }
  }
  return {};
}

}  // namespace recovery_ui::ui
