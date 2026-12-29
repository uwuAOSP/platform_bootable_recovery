/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/progress_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "recovery_ui/ui/scaffold.h"

namespace recovery_ui::ui {
namespace {

constexpr Color kGlifSurfaceCard{27, 30, 38, 255};
constexpr Color kGlifLogCard{23, 25, 32, 255};
constexpr Color kGlifTrackBg{36, 40, 52, 255};
constexpr Color kGlifAccentBlue{137, 180, 250, 255};
constexpr Color kGlifSuccessGreen{102, 217, 154, 255};
constexpr Color kGlifErrorRed{243, 139, 168, 255};
constexpr Color kGlifCmdGreen{166, 227, 161, 255};
constexpr Color kGlifCancelBg{36, 39, 49, 255};
constexpr Color kGlifCancelFocusedBg{52, 58, 76, 255};
constexpr Color kGlifCancelBorder{82, 88, 108, 255};

std::vector<std::string> WrapText(const Canvas& canvas, std::string_view text, int max_width,
                                  int pixel_size, text::Typeface typeface, text::Weight weight) {
  std::vector<std::string> lines;
  if (text.empty()) return lines;
  size_t pos = 0;
  while (pos < text.size()) {
    while (pos < text.size() && text[pos] == ' ') ++pos;
    if (pos >= text.size()) break;
    size_t line_end = pos;
    size_t last_space = std::string_view::npos;
    while (line_end < text.size()) {
      const size_t next = line_end + 1;
      if (text[line_end] == ' ') last_space = line_end;
      if (canvas.MeasureText(text.substr(pos, next - pos), pixel_size, typeface, weight) >
          max_width) {
        break;
      }
      line_end = next;
    }
    if (line_end < text.size() && last_space != std::string_view::npos && last_space > pos) {
      lines.emplace_back(text.substr(pos, last_space - pos));
      pos = last_space + 1;
    } else {
      if (line_end == pos) line_end = pos + 1;
      lines.emplace_back(text.substr(pos, line_end - pos));
      pos = line_end;
    }
  }
  return lines;
}

// Evaluates CubicBezier(x1, y1, x2, y2) at input fraction t in [0, 1].
float EvalCubicBezier(float t, float x1, float y1, float x2, float y2) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto sample_x = [&](float u) {
    const float inv = 1.0f - u;
    return 3.0f * inv * inv * u * x1 + 3.0f * inv * u * u * x2 + u * u * u;
  };
  auto sample_y = [&](float u) {
    const float inv = 1.0f - u;
    return 3.0f * inv * inv * u * y1 + 3.0f * inv * u * u * y2 + u * u * u;
  };
  float lo = 0.0f, hi = 1.0f;
  for (int i = 0; i < 12; ++i) {
    const float mid = 0.5f * (lo + hi);
    if (sample_x(mid) < t) lo = mid;
    else hi = mid;
  }
  return sample_y(0.5f * (lo + hi));
}

// MotionTokens.EasingEmphasizedAccelerateCubicBezier (0.3, 0.0, 0.8, 0.15) keyframe evaluator.
float EvalIndeterminateKeyframe(float ms, float delay_ms, float duration_ms) {
  if (ms <= delay_ms) return 0.0f;
  if (ms >= delay_ms + duration_ms) return 1.0f;
  return EvalCubicBezier((ms - delay_ms) / duration_ms, 0.3f, 0.0f, 0.8f, 0.15f);
}

void DrawWavySegment(Canvas& canvas, Rect bar, int seg_start, int seg_end, float amp,
                     float wavelength, float half_stroke, float phase, Color fill) {
  if (seg_end - seg_start < 2) return;
  const int cy = bar.y + bar.h / 2;
  const float k = (2.0f * 3.14159265f) / wavelength;
  const int pad = static_cast<int>(std::ceil(half_stroke)) + 2;
  const int mask_x0 = std::max(0, seg_start - pad);
  const int mask_x1 = std::min(bar.w, seg_end + pad);
  const int mask_w = mask_x1 - mask_x0;
  const int half_h = static_cast<int>(std::ceil(amp + half_stroke)) + 2;
  const int mask_h = half_h * 2 + 1;
  if (mask_w <= 0 || mask_h <= 0) return;

  std::vector<uint8_t> mask(static_cast<size_t>(mask_w) * mask_h, 0);
  const float x_start = static_cast<float>(seg_start) + half_stroke;
  const float x_end = std::max(x_start, static_cast<float>(seg_end) - half_stroke);
  const float y_start = amp * std::sin(k * x_start - phase);
  const float y_end = amp * std::sin(k * x_end - phase);
  const float cy_local = static_cast<float>(half_h);

  for (int mx = 0; mx < mask_w; ++mx) {
    const float x = static_cast<float>(mask_x0 + mx) + 0.5f;
    const float theta = k * x - phase;
    const float y_curve = amp * std::sin(theta);
    const float slope = amp * k * std::cos(theta);
    const float inv_norm = 1.0f / std::sqrt(1.0f + slope * slope);

    for (int my = 0; my < mask_h; ++my) {
      const float y = (static_cast<float>(my) + 0.5f) - cy_local;
      float dist = 1e9f;
      if (x >= x_start && x <= x_end) {
        dist = std::fabs(y - y_curve) * inv_norm - half_stroke;
      } else {
        const float cx = (x < x_start) ? x_start : x_end;
        const float cy_cap = (x < x_start) ? y_start : y_end;
        const float dx = x - cx;
        const float dy = y - cy_cap;
        dist = std::sqrt(dx * dx + dy * dy) - half_stroke;
      }
      const float cov = std::clamp(0.5f - dist * 0.85f, 0.0f, 1.0f);
      if (cov > 0.0f) {
        mask[static_cast<size_t>(my) * mask_w + mx] =
            static_cast<uint8_t>(std::lround(cov * 255.0f));
      }
    }
  }
  canvas.DrawAlphaMask(mask.data(), mask_w, mask_h, bar.x + mask_x0, cy - half_h, fill);
}

// Material 3 Expressive LinearWavyProgressIndicator using exact AndroidX tokens:
//   ActiveThickness = 4dp, ActiveWaveAmplitude = 3dp, TrackActiveSpace = 4dp, StopSize = 4dp,
//   Determinate wavelength = 40dp, Indeterminate wavelength = 20dp,
//   waveSpeed = 1 wavelength/sec (2*PI rad/s), Indeterminate cycle = 1750ms two-bar curve.
void DrawWavyLinearProgress(Canvas& canvas, Rect bar, bool determinate, float fraction,
                            float anim_time_sec, Color fill) {
  if (bar.w <= 0 || bar.h <= 0) return;

  const int track_h = std::max(3, canvas.Dp(4));
  const float half_stroke = static_cast<float>(track_h) * 0.5f;
  const float amp = std::max(2.0f, static_cast<float>(canvas.Dp(3)));
  const float wavelength =
      std::max(12.0f, static_cast<float>(canvas.Dp(determinate ? 40 : 20)));
  // Official M3 default: waveSpeed == wavelength (1 full cycle per second).
  const float wrapped_t = std::fmod(std::max(0.0f, anim_time_sec), 1.0f);
  const float phase = wrapped_t * (2.0f * 3.14159265f);
  const int gap = canvas.Dp(4);
  const int cy = bar.y + bar.h / 2;

  auto draw_track_span = [&](int x0, int x1) {
    x0 = std::max(0, x0);
    x1 = std::min(bar.w, x1);
    if (x1 - x0 >= track_h) {
      canvas.FillRoundedRect(Rect{bar.x + x0, cy - track_h / 2, x1 - x0, track_h},
                             CornerRadii::Uniform(track_h / 2), kGlifTrackBg);
    }
  };

  if (determinate) {
    const float clamped = std::clamp(fraction, 0.0f, 1.0f);
    const int seg_end = static_cast<int>(std::lround(bar.w * clamped));
    // Damp amplitude smoothly near 0% and 100% like WavyProgressIndicatorDefaults.indicatorAmplitude.
    const float amp_scale =
        (clamped <= 0.1f) ? (clamped / 0.1f) : ((clamped >= 0.95f) ? ((1.0f - clamped) / 0.05f) : 1.0f);
    draw_track_span(seg_end + gap, bar.w);
    if (bar.w - (seg_end + gap) >= track_h) {
      canvas.FillCircle(bar.Right() - track_h / 2, cy, track_h, fill);
    }
    DrawWavySegment(canvas, bar, 0, seg_end, amp * std::clamp(amp_scale, 0.0f, 1.0f), wavelength,
                    half_stroke, phase, fill);
    return;
  }

  // Indeterminate two-bar cycle (LinearAnimationDuration = 1750ms).
  const float ms = std::fmod(anim_time_sec * 1000.0f, 1750.0f);
  const float f_head = EvalIndeterminateKeyframe(ms, 0.0f, 1000.0f);
  const float f_tail = EvalIndeterminateKeyframe(ms, 250.0f, 1000.0f);
  const float s_head = EvalIndeterminateKeyframe(ms, 650.0f, 850.0f);
  const float s_tail = EvalIndeterminateKeyframe(ms, 900.0f, 850.0f);

  std::vector<std::pair<int, int>> segs;
  if (f_head - f_tail > 0.005f) {
    segs.emplace_back(static_cast<int>(std::lround(f_tail * bar.w)),
                      static_cast<int>(std::lround(f_head * bar.w)));
  }
  if (s_head - s_tail > 0.005f) {
    segs.emplace_back(static_cast<int>(std::lround(s_tail * bar.w)),
                      static_cast<int>(std::lround(s_head * bar.w)));
  }
  std::sort(segs.begin(), segs.end());

  // Draw straight track segments in the gaps around active wavy bars.
  int cursor = 0;
  for (const auto& [s0, s1] : segs) {
    draw_track_span(cursor, s0 - gap);
    cursor = std::max(cursor, s1 + gap);
  }
  draw_track_span(cursor, bar.w);

  for (const auto& [s0, s1] : segs) {
    DrawWavySegment(canvas, bar, s0, s1, amp, wavelength, half_stroke, phase, fill);
  }
}

// Pure Material 3 tonal log section: primary-tinted category header aligned with card inner padding
// above a borderless tonal surface card.
void DrawLogSection(Canvas& canvas, const Theme& theme, Rect region, const char* title,
                    const std::vector<std::string>& log_lines) {
  if (region.h < canvas.Dp(76)) return;

  const int pad_x = canvas.Dp(16);
  const int title_px = canvas.Dp(14);
  const int title_lh =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  canvas.DrawText(title, region.x + canvas.Dp(8), region.y, title_px,
                  text::Typeface::kGoogleSansFlex, text::Weight::kBold, kGlifAccentBlue);

  const int card_y = region.y + title_lh + canvas.Dp(8);
  const Rect card{region.x, card_y, region.w, std::max(1, region.Bottom() - card_y)};
  canvas.FillRoundedRect(card, CornerRadii::Uniform(canvas.Dp(20)), kGlifLogCard);

  const int pad_y = canvas.Dp(14);
  const Rect body = card.Inset(pad_x, pad_y);
  const int mono_px = canvas.Dp(10);
  const int lh =
      canvas.TextLineHeight(mono_px, text::Typeface::kJetBrainsMono, text::Weight::kRegular);
  const int step = lh + canvas.Dp(3);
  const int cell_w = std::max(
      1, canvas.MeasureText("M", mono_px, text::Typeface::kJetBrainsMono, text::Weight::kRegular));
  const int max_cols = std::max(16, body.w / cell_w);
  const int visible_rows = std::max(1, body.h / step);

  std::vector<std::string> wrapped;
  for (const auto& raw : log_lines) {
    if (raw.empty()) continue;
    for (size_t pos = 0; pos < raw.size(); pos += static_cast<size_t>(max_cols)) {
      wrapped.push_back(raw.substr(pos, static_cast<size_t>(max_cols)));
    }
  }

  canvas.PushClip(body);
  if (wrapped.empty()) {
    canvas.DrawText("Waiting for device logs...", body.x, body.y, mono_px,
                    text::Typeface::kJetBrainsMono, text::Weight::kRegular, theme.text_secondary);
  } else {
    const int total = static_cast<int>(wrapped.size());
    const int start = std::max(0, total - visible_rows);
    int y = body.y;
    for (int i = start; i < total; ++i) {
      const std::string& line = wrapped[static_cast<size_t>(i)];
      Color color = theme.text_primary;
      if (line.find("Error") != std::string::npos || line.find("failed") != std::string::npos ||
          line.find("Failed") != std::string::npos || line.find("E:") == 0) {
        color = kGlifErrorRed;
      } else if (line.find("Step ") == 0 || line.find("Installing") != std::string::npos ||
                 line.find("Verifying") != std::string::npos ||
                 line.find("Patching") != std::string::npos) {
        color = theme.brand_accent;
      } else if (line.find("completed") != std::string::npos ||
                 line.find("succeeded") != std::string::npos ||
                 line.find("done") != std::string::npos) {
        color = kGlifSuccessGreen;
      }
      canvas.DrawText(line, body.x, y, mono_px, text::Typeface::kJetBrainsMono,
                      text::Weight::kRegular, color);
      y += step;
    }
  }
  canvas.PopClip();
}

}  // namespace

bool ProgressPage::ShouldUseSideloadWaitingPage(const std::vector<std::string>& headers,
                                                const std::vector<std::string>& items) {
  if (headers.empty() || items.size() != 1) return false;
  const std::string& h = headers[0];
  return (h == "ADB Sideload" || h == "Rescue mode");
}

void ProgressPage::DrawSideloadWaiting(Canvas& canvas, const Theme& theme, int margin_x,
                                       int margin_y, const std::vector<std::string>& headers,
                                       const std::vector<std::string>& items, int selection,
                                       const std::vector<std::string>& log_lines,
                                       MenuPageLayout* out_layout, float anim_time_sec) {
  canvas.Clear(theme.bg);

  Rect back_bounds{};
  const int top_bar_bottom = Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y,
                                                  /*show_back=*/true,
                                                  /*back_focused=*/selection == -1, &back_bounds);

  const bool two_col = canvas.IsLandscape();
  const Rect content_frame = canvas.ContentFrame(margin_x, two_col ? 980.0f : 640.0f, 24.0f);
  const int col_gap = canvas.Dp(36);
  const int left_x = content_frame.x;
  const int left_w = two_col ? ((content_frame.w - col_gap) * 42 / 100) : content_frame.w;
  const int right_x = two_col ? (left_x + left_w + col_gap) : content_frame.x;
  const int right_w = two_col ? (content_frame.w - left_w - col_gap) : content_frame.w;
  const bool is_rescue = !headers.empty() && headers[0] == "Rescue mode";

  const std::string headline = is_rescue ? "Rescue mode" : "ADB Sideload";
  const std::string subtitle =
      is_rescue
          ? "Connect your device to a computer via USB and send a rescue package."
          : "Connect your device to a computer via USB and send the update package from your host.";

  int y = top_bar_bottom + canvas.Dp(two_col ? 28 : 22);
  const int title_px = canvas.Dp(two_col ? 32 : 30);
  const int title_lh =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
  const int desc_px = canvas.Dp(14);
  const int desc_lh =
      canvas.TextLineHeight(desc_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);

  if (two_col) {
    int ly = y;
    const int icon_px = canvas.Dp(44);
    canvas.DrawIconCentered(text::Icon::kInstall, Rect{left_x, ly, icon_px, icon_px}, icon_px,
                            kGlifAccentBlue);
    ly += icon_px + canvas.Dp(18);
    canvas.DrawText(headline, left_x, ly, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, theme.brand_title_white);
    ly += title_lh + canvas.Dp(12);
    for (const auto& line : WrapText(canvas, subtitle, left_w, desc_px,
                                     text::Typeface::kGoogleSansFlex, text::Weight::kRegular)) {
      canvas.DrawText(line, left_x, ly, desc_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kRegular, theme.text_secondary);
      ly += desc_lh + canvas.Dp(2);
    }
  } else {
    // Glif Expressive top icon centered on the same row as the back button & battery pill.
    const int bar_row_h = canvas.Dp(36);
    const Rect top_icon_row{0, top_bar_bottom - bar_row_h, canvas.Width(), bar_row_h};
    canvas.DrawIconCentered(text::Icon::kInstall, top_icon_row, canvas.Dp(40), kGlifAccentBlue);

    canvas.DrawText(headline, left_x, y, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, theme.brand_title_white);
    y += title_lh + canvas.Dp(10);
    for (const auto& line : WrapText(canvas, subtitle, left_w, desc_px,
                                     text::Typeface::kGoogleSansFlex, text::Weight::kRegular)) {
      canvas.DrawText(line, left_x, y, desc_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kRegular, theme.text_secondary);
      y += desc_lh + canvas.Dp(2);
    }
    y += canvas.Dp(18);
  }

  // Glif Expressive wavy indeterminate progress bar indicating active waiting state.
  const int bar_h = canvas.Dp(12);
  DrawWavyLinearProgress(canvas, Rect{right_x, y, right_w, bar_h}, /*determinate=*/false, 0.0f,
                         anim_time_sec, kGlifAccentBlue);
  y += bar_h + canvas.Dp(20);

  // Glif command instruction card.
  const int cmd_card_h = canvas.Dp(78);
  const Rect cmd_card{right_x, y, right_w, cmd_card_h};
  canvas.FillRoundedRect(cmd_card, CornerRadii::Uniform(canvas.Dp(18)), kGlifSurfaceCard);
  const int card_px = canvas.Dp(16);
  const int label_px = canvas.Dp(12);
  canvas.DrawText("Run on your computer", cmd_card.x + card_px, cmd_card.y + canvas.Dp(14),
                  label_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                  theme.text_secondary);

  const int cmd_px = canvas.Dp(13);
  const char* cmd_prefix = is_rescue ? "adb " : "adb sideload ";
  const char* cmd_arg = is_rescue ? "sideload <rescue.zip>" : "<filename.zip>";
  const int cmd_y = cmd_card.y + canvas.Dp(40);
  canvas.DrawText(cmd_prefix, cmd_card.x + card_px, cmd_y, cmd_px, text::Typeface::kJetBrainsMono,
                  text::Weight::kBold, kGlifCmdGreen);
  const int prefix_w = canvas.MeasureText(cmd_prefix, cmd_px, text::Typeface::kJetBrainsMono,
                                          text::Weight::kBold);
  canvas.DrawText(cmd_arg, cmd_card.x + card_px + prefix_w, cmd_y, cmd_px,
                  text::Typeface::kJetBrainsMono, text::Weight::kRegular, theme.brand_accent);
  y += cmd_card_h + canvas.Dp(22);

  // Bottom Glif action button ("Cancel").
  const int bottom_safe = std::max(margin_y, canvas.Dp(24));
  const int btn_h = canvas.Dp(48);
  const Rect cancel_rect = two_col
                               ? Rect{left_x, canvas.Height() - bottom_safe - btn_h,
                                      std::min(left_w, canvas.Dp(220)), btn_h}
                               : Rect{right_x, canvas.Height() - bottom_safe - btn_h, right_w,
                                      btn_h};

  // Live log section occupies the space between command card and bottom of viewport / button.
  const int log_bot = two_col ? (canvas.Height() - bottom_safe) : (cancel_rect.y - canvas.Dp(18));
  if (log_bot - y >= canvas.Dp(88)) {
    DrawLogSection(canvas, theme, Rect{right_x, y, right_w, log_bot - y}, "Status log", log_lines);
  }

  const bool cancel_focused = (selection == 0);
  const CornerRadii btn_r = CornerRadii::Uniform(btn_h / 2);
  canvas.FillRoundedRect(cancel_rect, btn_r,
                         cancel_focused ? kGlifCancelFocusedBg : kGlifCancelBg);
  canvas.StrokeRoundedRect(cancel_rect, btn_r, std::max(1, canvas.Dp(1)),
                           cancel_focused ? kGlifAccentBlue : kGlifCancelBorder);
  const std::string cancel_label = items.empty() ? "Cancel" : items[0];
  const int btn_px = canvas.Dp(15);
  const int tw = canvas.MeasureText(cancel_label, btn_px, text::Typeface::kGoogleSansFlex,
                                    text::Weight::kBold);
  canvas.DrawTextCenteredY(cancel_label, cancel_rect.x + (cancel_rect.w - tw) / 2, cancel_rect.y,
                           cancel_rect.h, btn_px, text::Typeface::kGoogleSansFlex,
                           text::Weight::kBold, theme.brand_title_white);

  if (out_layout) {
    out_layout->back_bounds = back_bounds;
    out_layout->items.clear();
    out_layout->items.push_back(MenuHitItem{cancel_rect, 0});
    out_layout->max_visible_items = 1;
  }
}

void ProgressPage::DrawProgress(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                                const ProgressState& state) {
  canvas.Clear(theme.bg);

  // No back button while an irreversible install/erase operation is running.
  const int top_bar_bottom = Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y,
                                                  /*show_back=*/false, /*back_focused=*/false,
                                                  nullptr);

  const bool two_col = canvas.IsLandscape();
  const Rect content_frame = canvas.ContentFrame(margin_x, two_col ? 980.0f : 640.0f, 24.0f);
  const int col_gap = canvas.Dp(36);
  const int left_x = content_frame.x;
  const int left_w = two_col ? ((content_frame.w - col_gap) * 42 / 100) : content_frame.w;
  const int right_x = two_col ? (left_x + left_w + col_gap) : content_frame.x;
  const int right_w = two_col ? (content_frame.w - left_w - col_gap) : content_frame.w;

  text::Icon icon = text::Icon::kInstall;
  Color accent = kGlifAccentBlue;
  std::string headline = "Installing update...";
  std::string subtitle = "Do not power off or disconnect your device until this finishes.";

  if (state.kind == ProgressKind::kErasing) {
    icon = text::Icon::kTrash;
    accent = kGlifErrorRed;
    headline = "Erasing data...";
    subtitle = "Formatting partitions. Your device will return to recovery when done.";
  } else if (state.kind == ProgressKind::kError) {
    icon = text::Icon::kWarning;
    accent = kGlifErrorRed;
    headline = "Installation failed";
    subtitle = "Review the installation log below for details.";
  } else if (state.determinate && state.fraction >= 0.999f) {
    accent = kGlifSuccessGreen;
    headline = "Finishing up...";
  }

  int y = top_bar_bottom + canvas.Dp(two_col ? 28 : 22);
  const int title_px = canvas.Dp(two_col ? 32 : 30);
  const int title_lh =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
  const int desc_px = canvas.Dp(14);
  const int desc_lh =
      canvas.TextLineHeight(desc_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);

  if (two_col) {
    int ly = y;
    const int icon_px = canvas.Dp(44);
    canvas.DrawIconCentered(icon, Rect{left_x, ly, icon_px, icon_px}, icon_px, accent);
    ly += icon_px + canvas.Dp(18);
    canvas.DrawText(headline, left_x, ly, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, theme.brand_title_white);
    ly += title_lh + canvas.Dp(12);
    for (const auto& line : WrapText(canvas, subtitle, left_w, desc_px,
                                     text::Typeface::kGoogleSansFlex, text::Weight::kRegular)) {
      canvas.DrawText(line, left_x, ly, desc_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kRegular, theme.text_secondary);
      ly += desc_lh + canvas.Dp(2);
    }
  } else {
    // Glif Expressive top icon centered on the same row as the top bar.
    const int bar_row_h = canvas.Dp(36);
    const Rect top_icon_row{0, top_bar_bottom - bar_row_h, canvas.Width(), bar_row_h};
    canvas.DrawIconCentered(icon, top_icon_row, canvas.Dp(40), accent);

    canvas.DrawText(headline, left_x, y, title_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kMedium, theme.brand_title_white);
    y += title_lh + canvas.Dp(10);
    for (const auto& line : WrapText(canvas, subtitle, left_w, desc_px,
                                     text::Typeface::kGoogleSansFlex, text::Weight::kRegular)) {
      canvas.DrawText(line, left_x, y, desc_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kRegular, theme.text_secondary);
      y += desc_lh + canvas.Dp(2);
    }
    y += canvas.Dp(22);
  }

  // Status + percentage row above the M3 linear progress bar.
  const int meta_px = canvas.Dp(13);
  const int meta_lh =
      canvas.TextLineHeight(meta_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  std::string left_meta = state.determinate ? "Progress" : "Working...";
  if (state.max_stage > 0 && state.stage >= 0) {
    left_meta = "Step " + std::to_string(state.stage + 1) + " of " + std::to_string(state.max_stage);
  }
  canvas.DrawText(left_meta, right_x, y, meta_px, text::Typeface::kGoogleSansFlex,
                  text::Weight::kBold, theme.text_secondary);
  if (state.determinate) {
    const int pct = std::clamp(static_cast<int>(std::lround(state.fraction * 100.0f)), 0, 100);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%%", pct);
    const int pct_w =
        canvas.MeasureText(buf, meta_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
    canvas.DrawText(buf, right_x + right_w - pct_w, y, meta_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kBold, accent);
  }
  y += meta_lh + canvas.Dp(10);

  // Material 3 Expressive wavy linear progress bar.
  const int bar_h = canvas.Dp(12);
  DrawWavyLinearProgress(canvas, Rect{right_x, y, right_w, bar_h}, state.determinate,
                         state.fraction, state.anim_time_sec, accent);
  y += bar_h + canvas.Dp(20);

  // Live installation logs section fills the rest of the viewport cleanly.
  const int bottom_safe = std::max(margin_y, canvas.Dp(24));
  const int log_h = canvas.Height() - bottom_safe - y;
  DrawLogSection(canvas, theme, Rect{right_x, y, right_w, log_h}, "Logs", state.log_lines);
}

}  // namespace recovery_ui::ui
