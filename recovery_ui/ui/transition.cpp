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

// Material 3 Emphasized Decelerate cubic bezier (0.05, 0.7, 0.1, 1.0).
float EvalEmphasizedDecelerate(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  constexpr float x1 = 0.05f, y1 = 0.7f, x2 = 0.1f, y2 = 1.0f;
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

}  // namespace recovery_ui::ui
