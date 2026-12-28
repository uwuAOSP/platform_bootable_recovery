/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/transition.h"

#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace recovery_ui::ui {
namespace {

float EvalCubicBezier(float t, float x1, float y1, float x2, float y2) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto sx = [&](float u) {
    const float inv = 1.0f - u;
    return 3.0f * inv * inv * u * x1 + 3.0f * inv * u * u * x2 + u * u * u;
  };
  auto sy = [&](float u) {
    const float inv = 1.0f - u;
    return 3.0f * inv * inv * u * y1 + 3.0f * inv * u * u * y2 + u * u * u;
  };
  float lo = 0.0f, hi = 1.0f;
  for (int i = 0; i < 12; ++i) {
    const float mid = 0.5f * (lo + hi);
    if (sx(mid) < t) lo = mid;
    else hi = mid;
  }
  return sy(0.5f * (lo + hi));
}

// Material 3 Emphasized Decelerate cubic bezier (0.05, 0.7, 0.1, 1.0).
float EvalEmphasizedDecelerate(float t) {
  return EvalCubicBezier(t, 0.05f, 0.7f, 0.1f, 1.0f);
}

// Material FastOutSlowInEasing cubic bezier (0.4, 0.0, 0.2, 1.0) used by RippleAnimation.kt.
float EvalFastOutSlowIn(float t) {
  return EvalCubicBezier(t, 0.4f, 0.0f, 0.2f, 1.0f);
}

float SdRoundedBox(float px, float py, float bx, float by, float r) {
  const float qx = std::fabs(px) - (bx - r);
  const float qy = std::fabs(py) - (by - r);
  const float ox = std::max(qx, 0.0f);
  const float oy = std::max(qy, 0.0f);
  return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

void BlitClipped(const GRSurface* src, int dx, int dy, int fb_w, int fb_h) {
  if (!src) return;
  const int sw = static_cast<int>(src->width);
  const int sh = static_cast<int>(src->height);
  const int x0 = std::max(0, dx);
  const int y0 = std::max(0, dy);
  const int x1 = std::min(fb_w, dx + sw);
  const int y1 = std::min(fb_h, dy + sh);
  if (x1 <= x0 || y1 <= y0) return;
  gr_blit(src, x0 - dx, y0 - dy, x1 - x0, y1 - y0, x0, y0);
}

}  // namespace

void PageTransition::Composite(const GRSurface* from, const GRSurface* to, TransitionType type,
                               float progress) {
  if (!from || !to) return;
  const int w = gr_fb_width();
  const int h = gr_fb_height();
  const float e = EvalEmphasizedDecelerate(progress);
  constexpr int kMaxScrimAlpha = 115;

  gr_color(17, 19, 21, 255);
  gr_clear();

  switch (type) {
    case TransitionType::kPush: {
      const int from_x = -static_cast<int>(std::lround(w * 0.18f * e));
      const int to_x = static_cast<int>(std::lround(w * (1.0f - e)));
      BlitClipped(from, from_x, 0, w, h);
      const int scrim = static_cast<int>(std::lround(kMaxScrimAlpha * e));
      if (scrim > 0 && to_x > 0) {
        gr_color(0, 0, 0, static_cast<unsigned char>(scrim));
        gr_fill(0, 0, to_x, h);
      }
      BlitClipped(to, to_x, 0, w, h);
      break;
    }
    case TransitionType::kPop: {
      const int to_x = -static_cast<int>(std::lround(w * 0.18f * (1.0f - e)));
      const int from_x = static_cast<int>(std::lround(w * e));
      BlitClipped(to, to_x, 0, w, h);
      const int scrim = static_cast<int>(std::lround(kMaxScrimAlpha * (1.0f - e)));
      if (scrim > 0 && from_x > 0) {
        gr_color(0, 0, 0, static_cast<unsigned char>(scrim));
        gr_fill(0, 0, from_x, h);
      }
      BlitClipped(from, from_x, 0, w, h);
      break;
    }
    case TransitionType::kSlideUp: {
      const int to_y = static_cast<int>(std::lround(h * (1.0f - e)));
      BlitClipped(from, 0, 0, w, h);
      const int scrim = static_cast<int>(std::lround(kMaxScrimAlpha * e));
      if (scrim > 0 && to_y > 0) {
        gr_color(0, 0, 0, static_cast<unsigned char>(scrim));
        gr_fill(0, 0, w, to_y);
      }
      BlitClipped(to, 0, to_y, w, h);
      break;
    }
    case TransitionType::kSlideDown: {
      const int from_y = static_cast<int>(std::lround(h * e));
      BlitClipped(to, 0, 0, w, h);
      const int scrim = static_cast<int>(std::lround(kMaxScrimAlpha * (1.0f - e)));
      if (scrim > 0 && from_y > 0) {
        gr_color(0, 0, 0, static_cast<unsigned char>(scrim));
        gr_fill(0, 0, w, from_y);
      }
      BlitClipped(from, 0, from_y, w, h);
      break;
    }
  }
}

void PageTransition::Play(const GRSurface* from, const GRSurface* to, TransitionType type,
                          int duration_ms) {
  if (!from || !to || duration_ms <= 0) {
    if (to) {
      BlitClipped(to, 0, 0, gr_fb_width(), gr_fb_height());
      gr_flip();
    }
    return;
  }

  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  const float dur = static_cast<float>(duration_ms);
  while (true) {
    const float elapsed_ms =
        std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    const float p = std::clamp(elapsed_ms / dur, 0.0f, 1.0f);
    Composite(from, to, type, p);
    gr_flip();
    if (p >= 1.0f) break;
    usleep(8000);  // Cap software pacing to ~60-120fps without busy-spinning.
  }
}

void PageTransition::CompositeRipple(const GRSurface* base, Rect bounds, int corner_radius,
                                     int touch_x, int touch_y, float elapsed_ms, float scale) {
  if (!base || bounds.Empty()) return;
  const int fb_w = gr_fb_width();
  const int fb_h = gr_fb_height();
  BlitClipped(base, 0, 0, fb_w, fb_h);

  // AndroidX RippleAnimation.kt constants:
  //   FadeInDuration = 75ms, RadiusDuration = 225ms, FadeOutDuration = 150ms,
  //   startRadius = max(w, h) * 0.3f, endRadius = hypot(w, h) / 2 + 10dp.
  constexpr float kRadiusDurationMs = 225.0f;
  constexpr float kFadeInMs = 50.0f;
  constexpr float kFadeOutStartMs = 150.0f;
  constexpr float kFadeOutDurationMs = 130.0f;
  constexpr float kBasePressedAlpha = 38.0f;  // ~15% white state layer on dark M3 cards.

  float alpha_mult = 1.0f;
  if (elapsed_ms < kFadeInMs) {
    alpha_mult = std::clamp(elapsed_ms / kFadeInMs, 0.0f, 1.0f);
  } else if (elapsed_ms > kFadeOutStartMs) {
    alpha_mult = 1.0f - std::clamp((elapsed_ms - kFadeOutStartMs) / kFadeOutDurationMs, 0.0f, 1.0f);
  }
  if (alpha_mult <= 0.005f) return;

  const Rect clipped = bounds.Intersect(Rect{0, 0, fb_w, fb_h});
  if (clipped.Empty()) return;

  const float bw = static_cast<float>(bounds.w);
  const float bh = static_cast<float>(bounds.h);
  const float start_r = std::max(bw, bh) * 0.3f;
  const float end_r = std::hypot(bw, bh) * 0.5f + 10.0f * scale;
  const float radius_pct = EvalFastOutSlowIn(std::clamp(elapsed_ms / kRadiusDurationMs, 0.0f, 1.0f));
  const float center_pct = std::clamp(elapsed_ms / kRadiusDurationMs, 0.0f, 1.0f);
  const float cur_r = start_r + (end_r - start_r) * radius_pct;

  const float ox = static_cast<float>(touch_x - bounds.x);
  const float oy = static_cast<float>(touch_y - bounds.y);
  const float tx = bw * 0.5f;
  const float ty = bh * 0.5f;
  const float cx = ox + (tx - ox) * center_pct;
  const float cy = oy + (ty - oy) * center_pct;

  const float r_box = std::clamp(static_cast<float>(corner_radius), 0.0f, std::min(bw, bh) * 0.5f);
  const float half_w = bw * 0.5f;
  const float half_h = bh * 0.5f;

  auto mask = GRSurface::Create(clipped.w, clipped.h, clipped.w, 1);
  if (!mask) return;
  uint8_t* dst = mask->data();
  const int off_x = clipped.x - bounds.x;
  const int off_y = clipped.y - bounds.y;
  const float max_alpha = kBasePressedAlpha * alpha_mult;

  for (int row = 0; row < clipped.h; ++row) {
    const float py = static_cast<float>(off_y + row) + 0.5f;
    const float dy_c = py - cy;
    const float dy_b = py - half_h;
    uint8_t* out_row = dst + static_cast<size_t>(row) * clipped.w;
    for (int col = 0; col < clipped.w; ++col) {
      const float px = static_cast<float>(off_x + col) + 0.5f;
      const float dx_c = px - cx;
      const float d_circle = std::sqrt(dx_c * dx_c + dy_c * dy_c) - cur_r;
      if (d_circle > 1.5f) {
        out_row[col] = 0;
        continue;
      }
      const float d_box = SdRoundedBox(px - half_w, dy_b, half_w, half_h, r_box);
      const float d = std::max(d_box, d_circle);
      const float cov = std::clamp(0.5f - d, 0.0f, 1.0f);
      out_row[col] = static_cast<uint8_t>(std::lround(cov * max_alpha));
    }
  }

  gr_color(255, 255, 255, 255);
  gr_texticon(clipped.x, clipped.y, mask.get());
}

void PageTransition::PlayRipple(const GRSurface* base, Rect bounds, int corner_radius, int touch_x,
                                int touch_y, float scale) {
  if (!base || bounds.Empty()) return;
  // Play the crisp expansion phase (165ms) right before handing off to the page transition.
  constexpr float kTapRippleDurationMs = 165.0f;
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  while (true) {
    const float elapsed_ms =
        std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    CompositeRipple(base, bounds, corner_radius, touch_x, touch_y, elapsed_ms, scale);
    gr_flip();
    if (elapsed_ms >= kTapRippleDurationMs) break;
    usleep(8000);
  }
}

}  // namespace recovery_ui::ui
