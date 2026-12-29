/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/fastbootd_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "recovery_ui/ui/scaffold.h"

namespace recovery_ui::ui {
namespace {

constexpr Color kFastbootAccent{0xFF, 0xB7, 0x4D, 0xFF};  // Warm amber for fastbootD progress.
constexpr Color kFastbootTrack{0x36, 0x39, 0x3F, 0xFF};

struct ActionIcon {
  text::Icon icon;
  Color color;
};

bool ContainsCI(std::string_view haystack, std::string_view needle) {
  if (needle.empty() || haystack.size() < needle.size()) return false;
  auto lower = [](unsigned char c) -> char {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
  };
  for (size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
    bool match = true;
    for (size_t j = 0; j < needle.size(); ++j) {
      if (lower(static_cast<unsigned char>(haystack[i + j])) !=
          lower(static_cast<unsigned char>(needle[j]))) {
        match = false;
        break;
      }
    }
    if (match) return true;
  }
  return false;
}

std::string FormatBytes(unsigned long long bytes) {
  char buf[32];
  if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
    std::snprintf(buf, sizeof(buf), "%.2f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
  } else if (bytes >= 1024ULL * 1024ULL) {
    std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else if (bytes >= 1024ULL) {
    std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
  } else {
    std::snprintf(buf, sizeof(buf), "%llu B", bytes);
  }
  return buf;
}

ActionIcon IconForFastbootAction(std::string_view label, const Theme& theme) {
  if (label == "System" || ContainsCI(label, "Reboot system")) {
    return {text::Icon::kAndroid, theme.positive};
  }
  if (label == "Bootloader" || ContainsCI(label, "bootloader")) {
    return {text::Icon::kChip, theme.text_primary};
  }
  if (label == "Recovery" || ContainsCI(label, "recovery")) {
    return {text::Icon::kRefresh, theme.text_primary};
  }
  return {text::Icon::kPower, theme.text_primary};
}

bool IsPowerOff(std::string_view label) {
  return ContainsCI(label, "Power off");
}

void DrawFastbootActionRow(Canvas& canvas, const Theme& theme, Rect bounds, CornerRadii radii,
                           std::string_view label, bool focused) {
  canvas.FillRoundedRect(bounds, radii, focused ? theme.surface_elevated : theme.surface);
  if (focused) {
    canvas.StrokeRoundedRect(bounds, radii, canvas.Dp(2), theme.focus_ring);
  }

  const ActionIcon ai = IconForFastbootAction(label, theme);
  const int pad_x = canvas.Dp(16);
  const int icon_px = canvas.Dp(22);
  const Rect icon_box{bounds.x + pad_x, bounds.y + (bounds.h - icon_px) / 2, icon_px, icon_px};
  canvas.DrawIconCentered(ai.icon, icon_box, icon_px, ai.color);

  const int text_x = icon_box.Right() + canvas.Dp(14);
  canvas.DrawTextCenteredY(label, text_x, bounds.y, bounds.h, canvas.Dp(15),
                           text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                           theme.text_primary);
}

void DrawFastbootWavyBar(Canvas& canvas, Rect bar, bool determinate, float fraction,
                         float anim_time_sec, Color fill) {
  if (bar.w <= 0 || bar.h <= 0) return;
  const int track_h = std::max(3, canvas.Dp(4));
  const float half_stroke = static_cast<float>(track_h) * 0.5f;
  const float amp = std::max(2.0f, static_cast<float>(canvas.Dp(3)));
  const float wavelength =
      std::max(12.0f, static_cast<float>(canvas.Dp(determinate ? 40 : 20)));
  const float phase = std::fmod(std::max(0.0f, anim_time_sec), 1.0f) * (2.0f * 3.14159265f);
  const int gap = canvas.Dp(4);
  const int cy = bar.y + bar.h / 2;

  auto draw_track = [&](int x0, int x1) {
    x0 = std::max(0, x0);
    x1 = std::min(bar.w, x1);
    if (x1 - x0 >= track_h) {
      canvas.FillRoundedRect(Rect{bar.x + x0, cy - track_h / 2, x1 - x0, track_h},
                             CornerRadii::Uniform(track_h / 2), kFastbootTrack);
    }
  };

  auto draw_wave_seg = [&](int s0, int s1, float a_cur) {
    s0 = std::clamp(s0, 0, bar.w);
    s1 = std::clamp(s1, 0, bar.w);
    if (s1 - s0 <= 1) return;
    const float k = (2.0f * 3.14159265f) / wavelength;
    const int pad = static_cast<int>(std::ceil(half_stroke)) + 2;
    const int x0 = std::max(0, s0 - pad);
    const int x1 = std::min(bar.w, s1 + pad);
    const int mw = x1 - x0;
    const int half_h = static_cast<int>(std::ceil(a_cur + half_stroke)) + 2;
    const int mh = half_h * 2 + 1;
    if (mw <= 0 || mh <= 0) return;

    std::vector<uint8_t> mask(static_cast<size_t>(mw) * static_cast<size_t>(mh), 0);
    const float xs = static_cast<float>(s0) + half_stroke;
    const float xe = std::max(xs, static_cast<float>(s1) - half_stroke);
    const float ys = a_cur * std::sin(k * xs - phase);
    const float ye = a_cur * std::sin(k * xe - phase);
    const float cy_l = static_cast<float>(half_h);

    for (int mx = 0; mx < mw; ++mx) {
      const float x = static_cast<float>(x0 + mx) + 0.5f;
      const float th = k * x - phase;
      const float yc = a_cur * std::sin(th);
      const float sl = a_cur * k * std::cos(th);
      const float inv = 1.0f / std::sqrt(1.0f + sl * sl);
      for (int my = 0; my < mh; ++my) {
        const float y = (static_cast<float>(my) + 0.5f) - cy_l;
        float d = 1e9f;
        if (x >= xs && x <= xe) {
          d = std::fabs(y - yc) * inv - half_stroke;
        } else {
          const float cx = (x < xs) ? xs : xe;
          const float cpy = (x < xs) ? ys : ye;
          d = std::hypot(x - cx, y - cpy) - half_stroke;
        }
        const float cov = std::clamp(0.5f - d * 0.85f, 0.0f, 1.0f);
        if (cov > 0.0f) {
          mask[static_cast<size_t>(my) * static_cast<size_t>(mw) + static_cast<size_t>(mx)] =
              static_cast<uint8_t>(std::lround(cov * 255.0f));
        }
      }
    }
    canvas.DrawAlphaMask(mask.data(), mw, mh, bar.x + x0, cy - half_h, fill);
  };

  if (determinate) {
    const float c = std::clamp(fraction, 0.0f, 1.0f);
    const int seg_end = static_cast<int>(std::lround(bar.w * c));
    const float amp_s = (c <= 0.1f) ? (c / 0.1f) : ((c >= 0.95f) ? ((1.0f - c) / 0.05f) : 1.0f);
    draw_track(seg_end + gap, bar.w);
    draw_wave_seg(0, seg_end, amp * std::clamp(amp_s, 0.0f, 1.0f));
  } else {
    const float ms = std::fmod(std::max(0.0f, anim_time_sec) * 1000.0f, 1400.0f);
    const float u = ms / 1400.0f;
    const float head = std::clamp(u * 1.45f, 0.0f, 1.0f);
    const float tail = std::clamp((u - 0.30f) * 1.45f, 0.0f, 1.0f);
    const int s0 = static_cast<int>(std::lround(tail * bar.w));
    const int s1 = static_cast<int>(std::lround(head * bar.w));
    draw_track(0, s0 - gap);
    draw_track(s1 + gap, bar.w);
    draw_wave_seg(s0, s1, amp);
  }
}

}  // namespace

bool FastbootdPage::ParseKmsgLine(std::string_view line, FastbootdProgress* progress) {
  if (!progress) return false;
  const size_t pos = line.find("[FBD] ");
  if (pos == std::string_view::npos) return false;

  std::string msg(line.substr(pos + 6));
  while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r')) {
    msg.pop_back();
  }

  unsigned long long done = 0, total = 0;
  char part[128] = {};
  if (std::sscanf(msg.c_str(), "DOWNLOAD %llu %llu", &done, &total) == 2 && total > 0) {
    progress->state = FastbootdOpState::kDownloading;
    progress->fraction = std::clamp(static_cast<float>(done) / static_cast<float>(total), 0.0f, 1.0f);
    progress->headline = "Receiving image...";
    progress->detail = FormatBytes(done) + " / " + FormatBytes(total);
    return true;
  }
  if (std::sscanf(msg.c_str(), "FLASH_START %127s %llu", part, &total) >= 1) {
    progress->state = FastbootdOpState::kFlashing;
    progress->fraction = 0.0f;
    progress->headline = std::string("Flashing ") + part + "...";
    progress->detail = (total > 0) ? ("Writing " + FormatBytes(total) + " to partition")
                                   : "Writing partition...";
    return true;
  }
  if (std::sscanf(msg.c_str(), "FLASH_DONE %127s", part) == 1) {
    progress->state = FastbootdOpState::kSuccess;
    progress->fraction = 1.0f;
    progress->headline = std::string("Flashed ") + part;
    progress->detail = "Completed successfully";
    return true;
  }
  if (std::sscanf(msg.c_str(), "ERASE_START %127s", part) == 1) {
    progress->state = FastbootdOpState::kErasing;
    progress->fraction = 0.0f;
    progress->headline = std::string("Erasing ") + part + "...";
    progress->detail = "Formatting partition";
    return true;
  }
  if (std::sscanf(msg.c_str(), "ERASE_DONE %127s", part) == 1) {
    progress->state = FastbootdOpState::kSuccess;
    progress->fraction = 1.0f;
    progress->headline = std::string("Erased ") + part;
    progress->detail = "Completed successfully";
    return true;
  }
  if (msg.rfind("FAIL ", 0) == 0) {
    progress->state = FastbootdOpState::kError;
    progress->fraction = 0.0f;
    progress->headline = "Fastboot operation failed";
    progress->detail = msg.substr(5);
    return true;
  }
  return false;
}

void FastbootdPage::Draw(Canvas& canvas, const Theme& theme, int margin_x, int margin_y,
                         const std::vector<std::string>& device_info_lines,
                         const std::vector<std::string>& items, int selection,
                         MenuPageLayout* out_layout, const FastbootdProgress* progress) {
  if (out_layout) {
    out_layout->back_bounds = Rect{};
    out_layout->items.clear();
    out_layout->max_visible_items = items.size();
  }

  canvas.Clear(theme.bg);

  const int top_bar_bottom =
      Scaffold::DrawTopBar(canvas, theme, margin_x, margin_y, /*show_back=*/false,
                           /*back_focused=*/false);

  const Rect content_frame = canvas.ContentFrame(margin_x, 620.0f, 16.0f);
  const int pad_x = content_frame.x;
  const int usable_w = content_frame.w;

  // Brand title: "uwuAOSP" (uwuCLI 3-stop gradient) + "fastbootD" (pure white).
  int y = top_bar_bottom + canvas.Dp(canvas.IsLandscape() ? 18 : 34);
  const int title_px = canvas.Dp(26);
  const int title_h =
      canvas.TextLineHeight(title_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  const int brand_w =
      canvas.MeasureText("uwuAOSP", title_px, text::Typeface::kOutfit, text::Weight::kBold);
  canvas.DrawTextGradientCenteredY("uwuAOSP", pad_x, y, title_h, title_px, text::Typeface::kOutfit,
                                   text::Weight::kBold, theme.brand_gradient_start,
                                   theme.brand_gradient_mid, theme.brand_gradient_end);
  canvas.DrawTextCenteredY("fastbootD", pad_x + brand_w + canvas.Dp(7), y, title_h, title_px,
                           text::Typeface::kGoogleSansFlex, text::Weight::kBold,
                           theme.brand_title_white);
  y += title_h + canvas.Dp(24);

  // Live Status & Progress Card.
  const int status_h = canvas.Dp(132);
  const Rect status_rect{pad_x, y, usable_w, status_h};
  canvas.FillRoundedRect(status_rect, CornerRadii::Uniform(canvas.Dp(20)), theme.surface);

  const bool has_op = (progress != nullptr && progress->state != FastbootdOpState::kIdle);
  if (!has_op) {
    const std::string status_text = "Ready for operation";
    const int status_px = canvas.Dp(15);
    const int status_w = canvas.MeasureText(status_text, status_px,
                                            text::Typeface::kGoogleSansFlex, text::Weight::kMedium);
    const int status_x = status_rect.x + (status_rect.w - status_w) / 2;
    const std::string subtitle = device_info_lines.empty() ? "" : device_info_lines[0];
    if (subtitle.empty()) {
      canvas.DrawTextCenteredY(status_text, status_x, status_rect.y, status_rect.h, status_px,
                               text::Typeface::kGoogleSansFlex, text::Weight::kMedium,
                               theme.text_primary);
    } else {
      const int sub_px = canvas.Dp(12);
      const int status_lh = canvas.TextLineHeight(status_px, text::Typeface::kGoogleSansFlex,
                                                  text::Weight::kMedium);
      const int sub_lh =
          canvas.TextLineHeight(sub_px, text::Typeface::kGoogleSansFlex, text::Weight::kRegular);
      const int gap = canvas.Dp(8);
      const int block_y = status_rect.y + (status_rect.h - (status_lh + gap + sub_lh)) / 2;
      const int sub_w = canvas.MeasureText(subtitle, sub_px, text::Typeface::kGoogleSansFlex,
                                           text::Weight::kRegular);
      canvas.DrawText(status_text, status_x, block_y, status_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kMedium, theme.text_primary);
      canvas.DrawText(subtitle, status_rect.x + (status_rect.w - sub_w) / 2,
                      block_y + status_lh + gap, sub_px, text::Typeface::kGoogleSansFlex,
                      text::Weight::kRegular, theme.text_secondary);
    }
  } else {
    const int inner_x = status_rect.x + canvas.Dp(18);
    const int inner_w = status_rect.w - canvas.Dp(36);
    const int head_px = canvas.Dp(16);
    const int sub_px = canvas.Dp(12);
    const int head_lh =
        canvas.TextLineHeight(head_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);

    Color accent = kFastbootAccent;
    if (progress->state == FastbootdOpState::kSuccess) accent = theme.positive;
    else if (progress->state == FastbootdOpState::kError) accent = theme.danger;

    const int head_y = status_rect.y + canvas.Dp(22);
    canvas.DrawText(progress->headline, inner_x, head_y, head_px, text::Typeface::kGoogleSansFlex,
                    text::Weight::kBold,
                    progress->state == FastbootdOpState::kError ? theme.danger : theme.text_primary);

    if (progress->state == FastbootdOpState::kDownloading) {
      const int pct = std::clamp(static_cast<int>(std::lround(progress->fraction * 100.0f)), 0, 100);
      const std::string pct_s = std::to_string(pct) + "%";
      const int pct_w = canvas.MeasureText(pct_s, head_px, text::Typeface::kGoogleSansFlex,
                                           text::Weight::kBold);
      canvas.DrawText(pct_s, inner_x + inner_w - pct_w, head_y, head_px,
                      text::Typeface::kGoogleSansFlex, text::Weight::kBold, accent);
    }

    const int bar_y = head_y + head_lh + canvas.Dp(18);
    const int bar_h = canvas.Dp(12);
    if (progress->state == FastbootdOpState::kDownloading) {
      DrawFastbootWavyBar(canvas, Rect{inner_x, bar_y, inner_w, bar_h}, /*determinate=*/true,
                          progress->fraction, progress->anim_time_sec, accent);
    } else if (progress->state == FastbootdOpState::kFlashing ||
               progress->state == FastbootdOpState::kErasing) {
      DrawFastbootWavyBar(canvas, Rect{inner_x, bar_y, inner_w, bar_h}, /*determinate=*/false, 0.0f,
                          progress->anim_time_sec, accent);
    } else {
      const int track_h = std::max(3, canvas.Dp(4));
      canvas.FillRoundedRect(Rect{inner_x, bar_y + (bar_h - track_h) / 2, inner_w, track_h},
                             CornerRadii::Uniform(track_h / 2), accent);
    }

    if (!progress->detail.empty()) {
      canvas.DrawText(progress->detail, inner_x, bar_y + bar_h + canvas.Dp(14), sub_px,
                      text::Typeface::kGoogleSansFlex, text::Weight::kRegular,
                      theme.text_secondary);
    }
  }
  y = status_rect.Bottom() + canvas.Dp(22);

  // "Reboot to..." section label (aligned with SettingsLib/Spa: 8dp inset, colorPrimary).
  const int sec_px = canvas.Dp(14);
  const int sec_h =
      canvas.TextLineHeight(sec_px, text::Typeface::kGoogleSansFlex, text::Weight::kBold);
  canvas.DrawText("Reboot to...", pad_x + canvas.Dp(8), y, sec_px, text::Typeface::kGoogleSansFlex,
                  text::Weight::kBold, theme.primary);
  y += sec_h + canvas.Dp(8);

  // Grouped action list (System / Bootloader / Recovery + isolated Power off).
  const int row_h = canvas.Dp(54);
  const int group_gap = canvas.Dp(2);
  const int isolated_gap = canvas.Dp(14);
  const int outer_r = canvas.Dp(20);
  const int inner_r = canvas.Dp(4);

  for (size_t i = 0; i < items.size(); ++i) {
    const bool isolated = (items.size() >= 2 && IsPowerOff(items[i]));
    if (i > 0) {
      const bool prev_isolated = (items.size() >= 2 && IsPowerOff(items[i - 1]));
      y += (isolated || prev_isolated) ? isolated_gap : group_gap;
    }

    const bool first_in_group = isolated || i == 0 || (items.size() >= 2 && IsPowerOff(items[i - 1]));
    const bool last_in_group =
        isolated || (i + 1 == items.size()) || (items.size() >= 2 && IsPowerOff(items[i + 1]));

    const Rect row_rect{pad_x, y, usable_w, row_h};
    const CornerRadii radii = CornerRadii::Grouped(first_in_group, last_in_group, outer_r, inner_r);
    DrawFastbootActionRow(canvas, theme, row_rect, radii, items[i],
                          static_cast<int>(i) == selection);
    if (out_layout) {
      out_layout->items.push_back(MenuHitItem{row_rect, static_cast<int>(i)});
    }
    y += row_h;
  }
}

}  // namespace recovery_ui::ui
