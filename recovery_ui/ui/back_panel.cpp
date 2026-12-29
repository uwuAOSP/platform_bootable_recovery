/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/back_panel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace recovery_ui::ui {
namespace {

float Lerp(float a, float b, float t) {
  return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

float DistToSegment(float px, float py, float ax, float ay, float bx, float by) {
  const float vx = bx - ax;
  const float vy = by - ay;
  const float wx = px - ax;
  const float wy = py - ay;
  const float len2 = vx * vx + vy * vy;
  const float t = (len2 > 1e-6f) ? std::clamp((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
  const float dx = wx - vx * t;
  const float dy = wy - vy * t;
  return std::sqrt(dx * dx + dy * dy);
}

void DrawDynamicChevron(Canvas& canvas, int cx, int cy, float dx_px, float dy_px, float thickness,
                        bool point_right, Color color) {
  if (color.a == 0 || dx_px < 1.0f || dy_px < 1.0f) return;
  const float half_stroke = std::max(0.8f, thickness * 0.5f);
  const int pad = static_cast<int>(std::ceil(half_stroke)) + 2;
  const int half_w = static_cast<int>(std::ceil(dx_px * 0.5f)) + pad;
  const int half_h = static_cast<int>(std::ceil(dy_px)) + pad;
  const int w = half_w * 2 + 1;
  const int h = half_h * 2 + 1;

  const float tip_x = static_cast<float>(half_w) + (point_right ? (dx_px * 0.5f) : (-dx_px * 0.5f));
  const float end_x = static_cast<float>(half_w) + (point_right ? (-dx_px * 0.5f) : (dx_px * 0.5f));
  const float mid_y = static_cast<float>(half_h);
  const float top_y = mid_y - dy_px;
  const float bot_y = mid_y + dy_px;

  std::vector<uint8_t> mask(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
  for (int y = 0; y < h; ++y) {
    const float py = static_cast<float>(y) + 0.5f;
    for (int x = 0; x < w; ++x) {
      const float px = static_cast<float>(x) + 0.5f;
      const float d1 = DistToSegment(px, py, end_x, top_y, tip_x, mid_y);
      const float d2 = DistToSegment(px, py, tip_x, mid_y, end_x, bot_y);
      const float d = std::min(d1, d2);
      const float cov = std::clamp(0.5f + (half_stroke - d), 0.0f, 1.0f);
      mask[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
          static_cast<uint8_t>(std::lround(cov * 255.0f));
    }
  }
  canvas.DrawAlphaMask(mask.data(), w, h, cx - half_w, cy - half_h, color);
}

struct TargetMetrics {
  float margin_dp;
  float bg_w_dp;
  float bg_h_dp;
  float edge_r_dp;
  float far_r_dp;
  float arrow_len_dp;
  float arrow_h_dp;
  float arrow_alpha;
};

TargetMetrics ComputeTargets(const BackPanelState& state, float scale) {
  const float pull_dp = state.pull_px / std::max(0.5f, scale);
  TargetMetrics m{};
  if (!state.triggered) {
    const float u = std::clamp(pull_dp / 16.0f, 0.0f, 1.0f);
    const float e = 1.0f - (1.0f - u) * (1.0f - u);
    m.margin_dp = 4.0f;
    m.bg_w_dp = Lerp(0.0f, 51.0f, e);
    m.bg_h_dp = Lerp(48.0f, 46.0f, e);
    m.edge_r_dp = Lerp(6.0f, 16.0f, e);
    m.far_r_dp = Lerp(6.0f, 20.0f, e);
    m.arrow_len_dp = Lerp(8.6f, 8.0f, e);
    m.arrow_h_dp = Lerp(5.0f, 5.6f, e);
    m.arrow_alpha = std::clamp((u - 0.165f) / 0.835f, 0.0f, 1.0f);
  } else {
    const float s = std::clamp((pull_dp - 16.0f) / 140.0f, 0.0f, 1.0f);
    const float e = 1.0f - (1.0f - s) * (1.0f - s);
    m.margin_dp = Lerp(14.0f, 18.0f, e);
    m.bg_w_dp = Lerp(48.0f, 60.0f, e);
    m.bg_h_dp = 48.0f;
    m.edge_r_dp = 24.0f;
    m.far_r_dp = 24.0f;
    m.arrow_len_dp = Lerp(6.4f, 5.6f, e);
    m.arrow_h_dp = Lerp(7.2f, 8.0f, e);
    m.arrow_alpha = 1.0f;
  }
  return m;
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

// Fast CPU-cached scaled & rounded-corner window blit for Android 17 Predictive Back.
void BlitScaledRoundedWindow(const GRSurface* src, Rect dst_rect, int corner_r, float alpha) {
  if (!src || !src->data() || dst_rect.Empty() || alpha <= 0.01f) return;
  const int fb_w = gr_fb_width();
  const int fb_h = gr_fb_height();
  const Rect clip = dst_rect.Intersect(Rect{0, 0, fb_w, fb_h});
  if (clip.Empty()) return;

  auto scaled = GRSurface::Create(clip.w, clip.h, static_cast<size_t>(clip.w) * 4, 4);
  if (!scaled) return;

  const uint32_t* src_px = reinterpret_cast<const uint32_t*>(src->data());
  const int src_stride = static_cast<int>(src->row_bytes / 4);
  const int src_w = static_cast<int>(src->width);
  const int src_h = static_cast<int>(src->height);
  uint32_t* out_px = reinterpret_cast<uint32_t*>(scaled->data());

  // Capture existing background under clip so rounded corners composite cleanly against underlying.
  std::unique_ptr<GRSurface> bg_snap;
  const bool need_bg_blend = (corner_r > 0 || alpha < 0.99f);
  if (need_bg_blend) {
    bg_snap = gr_capture_frame();
  }
  const uint32_t* bg_px = bg_snap ? reinterpret_cast<const uint32_t*>(bg_snap->data()) : nullptr;
  const int bg_stride = bg_snap ? static_cast<int>(bg_snap->row_bytes / 4) : 0;

  const float inv_w = static_cast<float>(src_w) / static_cast<float>(std::max(1, dst_rect.w));
  const float inv_h = static_cast<float>(src_h) / static_cast<float>(std::max(1, dst_rect.h));
  const int r = std::clamp(corner_r, 0, std::min(dst_rect.w, dst_rect.h) / 2);
  const float rf = static_cast<float>(r);
  const int off_x = clip.x - dst_rect.x;
  const int off_y = clip.y - dst_rect.y;

  // Precompute source X indices for speed.
  std::vector<int> sx_map(static_cast<size_t>(clip.w));
  for (int x = 0; x < clip.w; ++x) {
    sx_map[static_cast<size_t>(x)] =
        std::clamp(static_cast<int>((off_x + x + 0.5f) * inv_w), 0, src_w - 1);
  }

  auto blend32 = [](uint32_t fg, uint32_t bg, uint32_t a) -> uint32_t {
    if (a >= 255) return fg;
    if (a == 0) return bg;
    const uint32_t ia = 255 - a;
    const uint32_t r0 = (((fg & 0xFF) * a + (bg & 0xFF) * ia) / 255) & 0xFF;
    const uint32_t g0 = ((((fg >> 8) & 0xFF) * a + ((bg >> 8) & 0xFF) * ia) / 255) & 0xFF;
    const uint32_t b0 = ((((fg >> 16) & 0xFF) * a + ((bg >> 16) & 0xFF) * ia) / 255) & 0xFF;
    return r0 | (g0 << 8) | (b0 << 16) | 0xFF000000u;
  };

  const uint32_t base_a = static_cast<uint32_t>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));

  for (int y = 0; y < clip.h; ++y) {
    const int ly = off_y + y;
    const int sy = std::clamp(static_cast<int>((ly + 0.5f) * inv_h), 0, src_h - 1);
    const uint32_t* srow = src_px + static_cast<size_t>(sy) * src_stride;
    uint32_t* drow = out_px + static_cast<size_t>(y) * clip.w;
    const uint32_t* brow =
        bg_px ? (bg_px + static_cast<size_t>(clip.y + y) * bg_stride + clip.x) : nullptr;

    const bool in_corner_y = (r > 0) && (ly < r || ly >= dst_rect.h - r);
    const float cy = (ly < r) ? rf : static_cast<float>(dst_rect.h - r);
    const float dy = (static_cast<float>(ly) + 0.5f) - cy;
    const float dy2 = dy * dy;

    if (!in_corner_y && base_a >= 255) {
      for (int x = 0; x < clip.w; ++x) {
        drow[x] = srow[sx_map[static_cast<size_t>(x)]];
      }
    } else {
      for (int x = 0; x < clip.w; ++x) {
        const uint32_t fg = srow[sx_map[static_cast<size_t>(x)]];
        uint32_t a = base_a;
        if (in_corner_y) {
          const int lx = off_x + x;
          if (lx < r || lx >= dst_rect.w - r) {
            const float cx = (lx < r) ? rf : static_cast<float>(dst_rect.w - r);
            const float dx = (static_cast<float>(lx) + 0.5f) - cx;
            const float dist = std::sqrt(dx * dx + dy2);
            const float cov = std::clamp(rf + 0.5f - dist, 0.0f, 1.0f);
            a = static_cast<uint32_t>(std::lround(cov * static_cast<float>(base_a)));
          }
        }
        drow[x] = brow ? blend32(fg, brow[x], a) : fg;
      }
    }
  }

  gr_blit(scaled.get(), 0, 0, clip.w, clip.h, clip.x, clip.y);
}

}  // namespace

void BackPanelSpring::Step(float target, float stiffness, float damping_ratio, float dt_sec) {
  const float clamped_dt = std::clamp(dt_sec, 0.001f, 0.05f);
  constexpr int kSubsteps = 4;
  const float h = clamped_dt / static_cast<float>(kSubsteps);
  const float c = 2.0f * damping_ratio * std::sqrt(stiffness);
  for (int i = 0; i < kSubsteps; ++i) {
    const float accel = stiffness * (target - pos) - c * vel;
    vel += accel * h;
    pos += vel * h;
  }
}

void BackPanelAnimator::Step(const BackPanelState& state, float scale, float dt_sec) {
  const TargetMetrics t = ComputeTargets(state, scale);
  if (!initialized) {
    margin_dp.Snap(4.0f);
    bg_w_dp.Snap(0.0f);
    bg_h_dp.Snap(48.0f);
    edge_r_dp.Snap(6.0f);
    far_r_dp.Snap(6.0f);
    arrow_len_dp.Snap(8.6f);
    arrow_h_dp.Snap(5.0f);
    arrow_alpha.Snap(0.0f);
    initialized = true;
  }

  // Authentic AOSP EdgePanelParams.kt spring feel: snappy bouncy pop on active transition.
  const float body_k = state.triggered ? 900.0f : 700.0f;
  const float body_d = state.triggered ? 0.52f : 0.78f;
  const float arrow_k = state.triggered ? 1500.0f : 800.0f;
  const float arrow_d = state.triggered ? 0.36f : 0.75f;

  margin_dp.Step(t.margin_dp, body_k, body_d, dt_sec);
  bg_w_dp.Step(t.bg_w_dp, body_k, body_d, dt_sec);
  bg_h_dp.Step(t.bg_h_dp, body_k, body_d, dt_sec);
  edge_r_dp.Step(t.edge_r_dp, body_k, 0.72f, dt_sec);
  far_r_dp.Step(t.far_r_dp, body_k, 0.72f, dt_sec);
  arrow_len_dp.Step(t.arrow_len_dp, arrow_k, arrow_d, dt_sec);
  arrow_h_dp.Step(t.arrow_h_dp, arrow_k, arrow_d, dt_sec);
  arrow_alpha.Step(t.arrow_alpha, 900.0f, 0.90f, dt_sec);
}

void BackPanel::Draw(Canvas& canvas, const Theme& /*theme*/, const BackPanelState& state,
                     const BackPanelAnimator* anim) {
  if (!state.active || state.pull_px <= 0.5f) return;

  const float scale = canvas.Scale();
  const TargetMetrics direct = ComputeTargets(state, scale);
  const float margin_dp = (anim && anim->initialized) ? anim->margin_dp.pos : direct.margin_dp;
  const float bg_w_dp = (anim && anim->initialized) ? anim->bg_w_dp.pos : direct.bg_w_dp;
  const float bg_h_dp = (anim && anim->initialized) ? anim->bg_h_dp.pos : direct.bg_h_dp;
  const float edge_r_dp = (anim && anim->initialized) ? anim->edge_r_dp.pos : direct.edge_r_dp;
  const float far_r_dp = (anim && anim->initialized) ? anim->far_r_dp.pos : direct.far_r_dp;
  const float arrow_len_dp =
      (anim && anim->initialized) ? anim->arrow_len_dp.pos : direct.arrow_len_dp;
  const float arrow_h_dp = (anim && anim->initialized) ? anim->arrow_h_dp.pos : direct.arrow_h_dp;
  const float arrow_alpha =
      std::clamp((anim && anim->initialized) ? anim->arrow_alpha.pos : direct.arrow_alpha, 0.0f, 1.0f);

  const float ct = std::clamp(state.committed_t, 0.0f, 1.0f);
  const float size_scale = Lerp(1.0f, 0.85f, ct);
  const float overall_alpha = 1.0f - ct;
  if (overall_alpha <= 0.01f || bg_w_dp <= 1.0f) return;

  const int bg_w = std::max(1, static_cast<int>(std::lround(bg_w_dp * size_scale * scale)));
  const int bg_h = std::max(1, static_cast<int>(std::lround(bg_h_dp * size_scale * scale)));
  const int margin = std::max(0, static_cast<int>(std::lround(margin_dp * scale)));
  const int edge_r = std::clamp(static_cast<int>(std::lround(edge_r_dp * size_scale * scale)), 0,
                                std::min(bg_w, bg_h) / 2);
  const int far_r = std::clamp(static_cast<int>(std::lround(far_r_dp * size_scale * scale)), 0,
                               std::min(bg_w, bg_h) / 2);

  const int finger_offset = canvas.Dp(64);
  const int min_y = canvas.Dp(64);
  const int max_y = std::max(min_y, canvas.Height() - canvas.Dp(64));
  const int cy = std::clamp(state.touch_y - finger_offset, min_y, max_y);

  const int bg_x = state.from_left ? margin : (canvas.Width() - margin - bg_w);
  const Rect bg_rect{bg_x, cy - bg_h / 2, bg_w, bg_h};
  const CornerRadii radii = state.from_left ? CornerRadii{edge_r, far_r, far_r, edge_r}
                                            : CornerRadii{far_r, edge_r, edge_r, far_r};

  Color bg_color = state.triggered ? Color{0x28, 0x3B, 0x52, 0xFF} : Color{0x26, 0x2B, 0x32, 0xFF};
  bg_color.a = static_cast<uint8_t>(std::lround(overall_alpha * 255.0f));
  canvas.FillRoundedRect(bg_rect, radii, bg_color);

  if (arrow_alpha > 0.01f && bg_w >= canvas.Dp(18)) {
    Color arrow_color =
        state.triggered ? Color{0xC2, 0xE7, 0xFF, 0xFF} : Color{0xE3, 0xE3, 0xE3, 0xFF};
    arrow_color.a = static_cast<uint8_t>(std::lround(arrow_alpha * overall_alpha * 255.0f));
    const float thickness = std::max(2.0f, 4.0f * size_scale * scale);
    DrawDynamicChevron(canvas, bg_rect.x + bg_rect.w / 2, bg_rect.y + bg_rect.h / 2,
                       std::max(1.0f, arrow_len_dp) * size_scale * scale,
                       std::max(1.0f, arrow_h_dp) * size_scale * scale, thickness,
                       /*point_right=*/state.from_left, arrow_color);
  }
}

void BackPanel::CompositePredictiveBack(const GRSurface* underlying, const GRSurface* current,
                                        const BackPanelState& state, const Theme& theme,
                                        const BackPanelAnimator* anim) {
  if (!current) return;
  const int fb_w = gr_fb_width();
  const int fb_h = gr_fb_height();
  Canvas canvas(fb_w, fb_h);
  const float scale = canvas.Scale();
  const float pull_dp = state.pull_px / std::max(0.5f, scale);

  // Android 17 CrossActivityBackAnimation progress: decelerated over ~180dp pull.
  const float raw_p = std::clamp(pull_dp / 180.0f, 0.0f, 1.0f);
  const float p = 1.0f - (1.0f - raw_p) * (1.0f - raw_p);
  const float ct = std::clamp(state.committed_t, 0.0f, 1.0f);
  const float ct_ease = 1.0f - (1.0f - ct) * (1.0f - ct) * (1.0f - ct);

  // 1. Draw underlying parent page with parallax & brightening scrim.
  gr_color(17, 19, 21, 255);
  gr_clear();
  if (underlying) {
    const float parallax_frac = (1.0f - p) * (1.0f - ct_ease);
    const int under_dx =
        static_cast<int>(std::lround((state.from_left ? -1.0f : 1.0f) * fb_w * 0.06f * parallax_frac));
    BlitClipped(underlying, under_dx, 0, fb_w, fb_h);
    const int scrim_a = static_cast<int>(std::lround(115.0f * (1.0f - p * 0.45f) * (1.0f - ct_ease)));
    if (scrim_a > 0) {
      gr_color(0, 0, 0, static_cast<unsigned char>(scrim_a));
      gr_fill(0, 0, fb_w, fb_h);
    }
  }

  // 2. Scale & round the active foreground page (1.0 -> 0.90, 28dp rounded window corners).
  const float win_scale = Lerp(1.0f, 0.90f, p) * Lerp(1.0f, 0.88f, ct_ease);
  const int win_w = std::max(1, static_cast<int>(std::lround(fb_w * win_scale)));
  const int win_h = std::max(1, static_cast<int>(std::lround(fb_h * win_scale)));
  const float dir = state.from_left ? 1.0f : -1.0f;
  const int shift_x =
      static_cast<int>(std::lround(dir * (canvas.Dp(16) * p + fb_w * 0.28f * ct_ease)));
  const int shift_y = std::clamp(
      static_cast<int>(std::lround((state.touch_y - fb_h * 0.5f) * 0.04f * p)),
      -canvas.Dp(14), canvas.Dp(14));
  const Rect win_rect{(fb_w - win_w) / 2 + shift_x, (fb_h - win_h) / 2 + shift_y, win_w, win_h};
  const int corner_r = static_cast<int>(std::lround(canvas.Dp(28) * std::min(1.0f, p * 3.0f)));
  const float win_alpha = 1.0f - ct_ease;

  if (win_alpha > 0.01f) {
    BlitScaledRoundedWindow(current, win_rect, corner_r, win_alpha);
    if (corner_r > 2) {
      Color rim{255, 255, 255, static_cast<uint8_t>(std::lround(28.0f * win_alpha))};
      canvas.StrokeRoundedRect(win_rect, CornerRadii::Uniform(corner_r), std::max(1, canvas.Dp(1)),
                               rim);
    }
  }

  // 3. Draw spring-animated AOSP BackPanel indicator on top.
  Draw(canvas, theme, state, anim);
}

}  // namespace recovery_ui::ui
