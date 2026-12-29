/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#ifdef __ANDROID__
#include <android-base/properties.h>
#endif

#include "minui/minui.h"

namespace recovery_ui::ui {
namespace {

enum class Corner : uint8_t {
  kTopLeft = 0,
  kTopRight = 1,
  kBottomRight = 2,
  kBottomLeft = 3,
};

struct CachedMask {
  int width = 0;
  int height = 0;
  int ink_left = 0;
  int ink_top = 0;
  int ink_width = 0;
  int ink_height = 0;
  std::vector<uint8_t> alpha;
  std::unique_ptr<GRSurface> surface;
};

constexpr size_t kMaxMaskCacheEntries = 256;

std::mutex& CacheMutex() {
  static std::mutex mutex;
  return mutex;
}

std::unordered_map<uint64_t, std::shared_ptr<CachedMask>>& CornerMaskCache() {
  static std::unordered_map<uint64_t, std::shared_ptr<CachedMask>> cache;
  return cache;
}

std::unordered_map<std::string, std::shared_ptr<CachedMask>>& TextMaskCache() {
  static std::unordered_map<std::string, std::shared_ptr<CachedMask>> cache;
  return cache;
}

std::shared_ptr<CachedMask> MakeMask(int width, int height, std::vector<uint8_t> alpha) {
  auto mask = std::make_shared<CachedMask>();
  mask->width = width;
  mask->height = height;
  mask->alpha = std::move(alpha);

  int min_x = width;
  int min_y = height;
  int max_x = -1;
  int max_y = -1;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      if (mask->alpha[static_cast<size_t>(y) * width + x] > 16) {
        min_x = std::min(min_x, x);
        min_y = std::min(min_y, y);
        max_x = std::max(max_x, x);
        max_y = std::max(max_y, y);
      }
    }
  }
  if (max_x >= min_x && max_y >= min_y) {
    mask->ink_left = min_x;
    mask->ink_top = min_y;
    mask->ink_width = max_x - min_x + 1;
    mask->ink_height = max_y - min_y + 1;
  } else {
    mask->ink_left = 0;
    mask->ink_top = 0;
    mask->ink_width = width;
    mask->ink_height = height;
  }

  if (width > 0 && height > 0) {
    auto surface = GRSurface::Create(width, height, width, 1);
    if (surface) {
      std::copy(mask->alpha.begin(), mask->alpha.end(), surface->data());
      mask->surface = std::move(surface);
    }
  }
  return mask;
}

// Generates a smooth 8-bit SDF anti-aliased quarter-circle fill or ring mask.
std::shared_ptr<CachedMask> GetCornerMask(int radius, int stroke_width, Corner corner) {
  const uint64_t key = (static_cast<uint64_t>(radius) << 24) |
                       (static_cast<uint64_t>(stroke_width) << 8) |
                       static_cast<uint64_t>(corner);
  std::lock_guard<std::mutex> lock(CacheMutex());
  auto& cache = CornerMaskCache();
  if (auto it = cache.find(key); it != cache.end()) {
    return it->second;
  }
  if (cache.size() >= kMaxMaskCacheEntries) {
    cache.clear();
  }

  std::vector<uint8_t> alpha(static_cast<size_t>(radius) * radius, 0);
  const float r = static_cast<float>(radius);
  const float inner_r = stroke_width > 0 ? std::max(0.0f, r - static_cast<float>(stroke_width))
                                         : 0.0f;
  const float cx = (corner == Corner::kTopLeft || corner == Corner::kBottomLeft) ? r : 0.0f;
  const float cy = (corner == Corner::kTopLeft || corner == Corner::kTopRight) ? r : 0.0f;

  for (int y = 0; y < radius; ++y) {
    const float dy = (static_cast<float>(y) + 0.5f) - cy;
    for (int x = 0; x < radius; ++x) {
      const float dx = (static_cast<float>(x) + 0.5f) - cx;
      const float dist = std::hypot(dx, dy);
      const float outer_cov = std::clamp(r + 0.5f - dist, 0.0f, 1.0f);
      float cov = outer_cov;
      if (stroke_width > 0 && inner_r > 0.0f) {
        const float inner_cov = std::clamp(inner_r + 0.5f - dist, 0.0f, 1.0f);
        cov = std::clamp(outer_cov - inner_cov, 0.0f, 1.0f);
      }
      alpha[static_cast<size_t>(y) * radius + x] =
          static_cast<uint8_t>(std::lround(cov * 255.0f));
    }
  }

  auto mask = MakeMask(radius, radius, std::move(alpha));
  cache.emplace(key, mask);
  return mask;
}

std::shared_ptr<CachedMask> GetTextMask(std::string_view text, int pixel_size,
                                        text::Typeface typeface, text::Weight weight) {
  std::string key;
  key.reserve(text.size() + 24);
  key.append("T:");
  key.append(std::to_string(pixel_size));
  key.push_back(':');
  key.push_back(typeface == text::Typeface::kOutfit
                    ? 'O'
                    : (typeface == text::Typeface::kJetBrainsMono ? 'J' : 'G'));
  key.push_back(weight == text::Weight::kBold
                    ? 'B'
                    : (weight == text::Weight::kMedium ? 'M' : 'R'));
  key.push_back(':');
  key.append(text);

  std::lock_guard<std::mutex> lock(CacheMutex());
  auto& cache = TextMaskCache();
  if (auto it = cache.find(key); it != cache.end()) {
    return it->second;
  }
  if (cache.size() >= kMaxMaskCacheEntries) {
    cache.clear();
  }

  auto bitmap = text::Rasterize(text, pixel_size, typeface, weight);
  auto mask = MakeMask(bitmap.width, bitmap.height, std::move(bitmap.alpha));
  cache.emplace(std::move(key), mask);
  return mask;
}

std::shared_ptr<CachedMask> GetIconMask(text::Icon icon, int pixel_size,
                                        text::IconVariant variant) {
  std::string key = "I:" + std::to_string(static_cast<int>(icon)) + ":" +
                    std::to_string(pixel_size) + ":" +
                    (variant == text::IconVariant::kFilled ? "F" : "O");

  std::lock_guard<std::mutex> lock(CacheMutex());
  auto& cache = TextMaskCache();
  if (auto it = cache.find(key); it != cache.end()) {
    return it->second;
  }
  if (cache.size() >= kMaxMaskCacheEntries) {
    cache.clear();
  }

  auto bitmap = text::RasterizeIcon(icon, pixel_size, variant);
  auto mask = MakeMask(bitmap.width, bitmap.height, std::move(bitmap.alpha));
  cache.emplace(std::move(key), mask);
  return mask;
}

CornerRadii ClampRadii(Rect rect, CornerRadii r) {
  r.tl = std::max(0, r.tl);
  r.tr = std::max(0, r.tr);
  r.br = std::max(0, r.br);
  r.bl = std::max(0, r.bl);
  if (rect.Empty()) return CornerRadii{0, 0, 0, 0};

  float factor = 1.0f;
  if (r.tl + r.tr > rect.w) factor = std::min(factor, static_cast<float>(rect.w) / (r.tl + r.tr));
  if (r.bl + r.br > rect.w) factor = std::min(factor, static_cast<float>(rect.w) / (r.bl + r.br));
  if (r.tl + r.bl > rect.h) factor = std::min(factor, static_cast<float>(rect.h) / (r.tl + r.bl));
  if (r.tr + r.br > rect.h) factor = std::min(factor, static_cast<float>(rect.h) / (r.tr + r.br));

  if (factor < 1.0f) {
    r.tl = static_cast<int>(std::floor(r.tl * factor));
    r.tr = static_cast<int>(std::floor(r.tr * factor));
    r.br = static_cast<int>(std::floor(r.br * factor));
    r.bl = static_cast<int>(std::floor(r.bl * factor));
  }
  return r;
}

}  // namespace

float Canvas::ComputeScale(int width, int height) {
  const int min_dim = std::min(width, height);
  const bool landscape = width > height;
#ifdef __ANDROID__
  const int lcd_density = android::base::GetIntProperty("ro.sf.lcd_density", 0);
  if (lcd_density >= 160 && lcd_density <= 640) {
    const float density_scale = static_cast<float>(lcd_density) / 160.0f;
    const float sw_dp = static_cast<float>(min_dim) / density_scale;
    if (landscape || sw_dp >= 560.0f) {
      return std::clamp(density_scale, 1.25f, 3.0f);
    }
  }
#endif
  if (landscape || min_dim >= 1500) {
    return std::clamp(static_cast<float>(min_dim) / 720.0f, 1.25f, 2.75f);
  }
  return std::max(0.75f, static_cast<float>(min_dim) / 360.0f);
}

Canvas::Canvas(int width, int height)
    : width_(width),
      height_(height),
      scale_(ComputeScale(width, height)) {
  clip_stack_.push_back(Rect{0, 0, width_, height_});
}

bool Canvas::IsTwoPane() const {
  const float w_dp = static_cast<float>(width_) / scale_;
  const float h_dp = static_cast<float>(height_) / scale_;
  const float sw_dp = std::min(w_dp, h_dp);
  return w_dp >= 720.0f && h_dp >= 600.0f && sw_dp >= 600.0f;
}

int Canvas::SplitPaneX() const {
  return static_cast<int>(std::lround(static_cast<float>(width_) * 0.3636f));
}

Rect Canvas::ContentFrame(int margin_x, float max_dp, float min_pad_dp) const {
  return ContentFrameIn(Rect{0, 0, width_, height_}, margin_x, max_dp, min_pad_dp);
}

Rect Canvas::ContentFrameIn(Rect bounds, int margin_x, float max_dp, float min_pad_dp) const {
  const int pad_x = std::max(margin_x, Dp(min_pad_dp));
  const int avail_w = std::max(1, bounds.w - 2 * pad_x);
  const int max_w = Dp(max_dp);
  const int content_w = std::min(avail_w, max_w);
  const int content_x = bounds.x + (bounds.w - content_w) / 2;
  return Rect{content_x, bounds.y, content_w, bounds.h};
}

int Canvas::Dp(float value) const {
  if (value == 0.0f) return 0;
  const int rounded = static_cast<int>(std::lround(value * scale_));
  return value > 0.0f ? std::max(1, rounded) : std::min(-1, rounded);
}

void Canvas::PushClip(Rect rect) {
  clip_stack_.push_back(ClipRect().Intersect(rect));
}

void Canvas::PopClip() {
  if (clip_stack_.size() > 1) {
    clip_stack_.pop_back();
  }
}

Rect Canvas::ClipRect() const {
  return clip_stack_.back();
}

void Canvas::Clear(Color color) {
  gr_color(color.r, color.g, color.b, color.a);
  gr_clear();
}

void Canvas::FillRect(Rect rect, Color color) {
  if (color.a == 0) return;
  const Rect clipped = rect.Intersect(ClipRect());
  if (clipped.Empty()) return;
  gr_color(color.r, color.g, color.b, color.a);
  gr_fill(clipped.x, clipped.y, clipped.Right(), clipped.Bottom());
}

void Canvas::DrawAlphaMaskClipped(const uint8_t* alpha, int src_w, int src_h, int x, int y,
                                  Color color) {
  if (!alpha || src_w <= 0 || src_h <= 0 || color.a == 0) return;
  const Rect dst{x, y, src_w, src_h};
  const Rect clipped = dst.Intersect(ClipRect());
  if (clipped.Empty()) return;

  gr_color(color.r, color.g, color.b, color.a);
  if (clipped.x == x && clipped.y == y && clipped.w == src_w && clipped.h == src_h) {
    auto surface = GRSurface::Create(src_w, src_h, src_w, 1);
    if (!surface) return;
    std::copy(alpha, alpha + static_cast<size_t>(src_w) * src_h, surface->data());
    gr_texticon(x, y, surface.get());
    return;
  }

  auto surface = GRSurface::Create(clipped.w, clipped.h, clipped.w, 1);
  if (!surface) return;
  const int sx = clipped.x - x;
  const int sy = clipped.y - y;
  for (int row = 0; row < clipped.h; ++row) {
    const uint8_t* src_row = alpha + static_cast<size_t>(sy + row) * src_w + sx;
    uint8_t* dst_row = surface->data() + static_cast<size_t>(row) * clipped.w;
    std::copy(src_row, src_row + clipped.w, dst_row);
  }
  gr_texticon(clipped.x, clipped.y, surface.get());
}

void Canvas::FillRoundedRect(Rect rect, CornerRadii radii, Color color) {
  if (rect.Empty() || color.a == 0) return;
  const CornerRadii r = ClampRadii(rect, radii);

  if (r.tl == 0 && r.tr == 0 && r.br == 0 && r.bl == 0) {
    FillRect(rect, color);
    return;
  }

  const int top_h = std::max(r.tl, r.tr);
  const int bot_h = std::max(r.bl, r.br);

  auto draw_cached_corner = [&](int radius, Corner corner, int cx, int cy) {
    if (radius <= 0) return;
    auto mask = GetCornerMask(radius, 0, corner);
    const Rect dst{cx, cy, radius, radius};
    const Rect clipped = dst.Intersect(ClipRect());
    if (clipped.Empty()) return;
    if (mask->surface && clipped.x == cx && clipped.y == cy && clipped.w == radius &&
        clipped.h == radius) {
      gr_color(color.r, color.g, color.b, color.a);
      gr_texticon(cx, cy, mask->surface.get());
    } else {
      DrawAlphaMaskClipped(mask->alpha.data(), radius, radius, cx, cy, color);
    }
  };

  // Top band (non-overlapping).
  if (top_h > 0) {
    draw_cached_corner(r.tl, Corner::kTopLeft, rect.x, rect.y);
    if (r.tl < top_h) {
      FillRect(Rect{rect.x, rect.y + r.tl, r.tl, top_h - r.tl}, color);
    }
    FillRect(Rect{rect.x + r.tl, rect.y, rect.w - r.tl - r.tr, top_h}, color);
    draw_cached_corner(r.tr, Corner::kTopRight, rect.Right() - r.tr, rect.y);
    if (r.tr < top_h) {
      FillRect(Rect{rect.Right() - r.tr, rect.y + r.tr, r.tr, top_h - r.tr}, color);
    }
  }

  // Middle band.
  if (top_h + bot_h < rect.h) {
    FillRect(Rect{rect.x, rect.y + top_h, rect.w, rect.h - top_h - bot_h}, color);
  }

  // Bottom band (non-overlapping).
  if (bot_h > 0) {
    draw_cached_corner(r.bl, Corner::kBottomLeft, rect.x, rect.Bottom() - r.bl);
    if (r.bl < bot_h) {
      FillRect(Rect{rect.x, rect.Bottom() - bot_h, r.bl, bot_h - r.bl}, color);
    }
    FillRect(Rect{rect.x + r.bl, rect.Bottom() - bot_h, rect.w - r.bl - r.br, bot_h}, color);
    draw_cached_corner(r.br, Corner::kBottomRight, rect.Right() - r.br, rect.Bottom() - r.br);
    if (r.br < bot_h) {
      FillRect(Rect{rect.Right() - r.br, rect.Bottom() - bot_h, r.br, bot_h - r.br}, color);
    }
  }
}

void Canvas::StrokeRoundedRect(Rect rect, CornerRadii radii, int stroke_width, Color color) {
  if (rect.Empty() || stroke_width <= 0 || color.a == 0) return;
  const int sw = std::min(stroke_width, std::min(rect.w, rect.h) / 2);
  if (sw <= 0) return;

  const CornerRadii r = ClampRadii(rect, radii);

  auto draw_corner_ring = [&](int radius, Corner corner, int cx, int cy) {
    if (radius <= 0) return;
    auto mask = GetCornerMask(radius, sw, corner);
    const Rect dst{cx, cy, radius, radius};
    const Rect clipped = dst.Intersect(ClipRect());
    if (clipped.Empty()) return;
    if (mask->surface && clipped.x == cx && clipped.y == cy && clipped.w == radius &&
        clipped.h == radius) {
      gr_color(color.r, color.g, color.b, color.a);
      gr_texticon(cx, cy, mask->surface.get());
    } else {
      DrawAlphaMaskClipped(mask->alpha.data(), radius, radius, cx, cy, color);
    }
  };

  draw_corner_ring(r.tl, Corner::kTopLeft, rect.x, rect.y);
  draw_corner_ring(r.tr, Corner::kTopRight, rect.Right() - r.tr, rect.y);
  draw_corner_ring(r.br, Corner::kBottomRight, rect.Right() - r.br, rect.Bottom() - r.br);
  draw_corner_ring(r.bl, Corner::kBottomLeft, rect.x, rect.Bottom() - r.bl);

  // Straight edges between corners (non-overlapping).
  const int top_left_span = std::max(r.tl, 0);
  const int top_right_span = std::max(r.tr, 0);
  const int bot_left_span = std::max(r.bl, 0);
  const int bot_right_span = std::max(r.br, 0);

  FillRect(Rect{rect.x + top_left_span, rect.y, rect.w - top_left_span - top_right_span, sw},
           color);
  FillRect(Rect{rect.x + bot_left_span, rect.Bottom() - sw,
                rect.w - bot_left_span - bot_right_span, sw},
           color);

  const int left_top = std::max(r.tl, sw);
  const int left_bot = std::max(r.bl, sw);
  FillRect(Rect{rect.x, rect.y + left_top, sw, rect.h - left_top - left_bot}, color);

  const int right_top = std::max(r.tr, sw);
  const int right_bot = std::max(r.br, sw);
  FillRect(Rect{rect.Right() - sw, rect.y + right_top, sw, rect.h - right_top - right_bot}, color);
}

void Canvas::FillCircle(int cx, int cy, int diameter, Color color) {
  if (diameter <= 0) return;
  const int r = diameter / 2;
  FillRoundedRect(Rect{cx - r, cy - r, diameter, diameter}, CornerRadii::Uniform(r), color);
}

int Canvas::MeasureText(std::string_view text, int pixel_size, text::Typeface typeface,
                        text::Weight weight) const {
  return text::Measure(text, pixel_size, typeface, weight);
}

int Canvas::TextLineHeight(int pixel_size, text::Typeface typeface, text::Weight weight) const {
  return text::LineHeight(pixel_size, typeface, weight);
}

void Canvas::DrawText(std::string_view text, int x, int y, int pixel_size, text::Typeface typeface,
                      text::Weight weight, Color color) {
  if (text.empty() || color.a == 0) return;
  auto mask = GetTextMask(text, pixel_size, typeface, weight);
  const Rect dst{x, y, mask->width, mask->height};
  const Rect clipped = dst.Intersect(ClipRect());
  if (clipped.Empty()) return;
  if (mask->surface && clipped.x == x && clipped.y == y && clipped.w == mask->width &&
      clipped.h == mask->height) {
    gr_color(color.r, color.g, color.b, color.a);
    gr_texticon(x, y, mask->surface.get());
  } else {
    DrawAlphaMaskClipped(mask->alpha.data(), mask->width, mask->height, x, y, color);
  }
}

void Canvas::DrawTextCenteredY(std::string_view text, int x, int top, int height, int pixel_size,
                               text::Typeface typeface, text::Weight weight, Color color) {
  if (text.empty() || color.a == 0) return;
  auto mask = GetTextMask(text, pixel_size, typeface, weight);
  const int y = top + (height - mask->ink_height) / 2 - mask->ink_top;
  const Rect dst{x, y, mask->width, mask->height};
  const Rect clipped = dst.Intersect(ClipRect());
  if (clipped.Empty()) return;
  if (mask->surface && clipped.x == x && clipped.y == y && clipped.w == mask->width &&
      clipped.h == mask->height) {
    gr_color(color.r, color.g, color.b, color.a);
    gr_texticon(x, y, mask->surface.get());
  } else {
    DrawAlphaMaskClipped(mask->alpha.data(), mask->width, mask->height, x, y, color);
  }
}

void Canvas::DrawTextGradientCenteredY(std::string_view text, int x, int top, int height,
                                       int pixel_size, text::Typeface typeface, text::Weight weight,
                                       Color start_color, Color mid_color, Color end_color) {
  if (text.empty() || (start_color.a == 0 && mid_color.a == 0 && end_color.a == 0)) return;
  auto mask = GetTextMask(text, pixel_size, typeface, weight);
  const int y = top + (height - mask->ink_height) / 2 - mask->ink_top;
  const Rect dst{x, y, mask->width, mask->height};
  const Rect clipped = dst.Intersect(ClipRect());
  if (clipped.Empty()) return;

  auto col_surface = GRSurface::Create(1, clipped.h, 1, 1);
  if (!col_surface) return;

  const int sx_base = clipped.x - x;
  const int sy_base = clipped.y - y;
  const float span = static_cast<float>(std::max(1, mask->ink_width - 1));
  uint8_t* col_dst = col_surface->data();

  auto lerp_u8 = [](uint8_t a, uint8_t b, float t) -> uint8_t {
    return static_cast<uint8_t>(std::clamp(
        std::lround(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * t),
        0L, 255L));
  };

  for (int col = 0; col < clipped.w; ++col) {
    const int sx = sx_base + col;
    bool has_ink = false;
    for (int row = 0; row < clipped.h; ++row) {
      const uint8_t a =
          mask->alpha[static_cast<size_t>(sy_base + row) * mask->width + sx];
      col_dst[row] = a;
      if (a != 0) has_ink = true;
    }
    if (!has_ink) continue;

    const float t = std::clamp(static_cast<float>(sx - mask->ink_left) / span, 0.0f, 1.0f);
    const Color c0 = t < 0.5f ? start_color : mid_color;
    const Color c1 = t < 0.5f ? mid_color : end_color;
    const float local_t = t < 0.5f ? (t * 2.0f) : ((t - 0.5f) * 2.0f);
    gr_color(lerp_u8(c0.r, c1.r, local_t), lerp_u8(c0.g, c1.g, local_t),
             lerp_u8(c0.b, c1.b, local_t), lerp_u8(c0.a, c1.a, local_t));
    gr_texticon(clipped.x + col, clipped.y, col_surface.get());
  }
}

void Canvas::DrawIcon(text::Icon icon, int x, int y, int pixel_size, Color color,
                      text::IconVariant variant) {
  if (color.a == 0) return;
  auto mask = GetIconMask(icon, pixel_size, variant);
  const Rect dst{x, y, mask->width, mask->height};
  const Rect clipped = dst.Intersect(ClipRect());
  if (clipped.Empty()) return;
  if (mask->surface && clipped.x == x && clipped.y == y && clipped.w == mask->width &&
      clipped.h == mask->height) {
    gr_color(color.r, color.g, color.b, color.a);
    gr_texticon(x, y, mask->surface.get());
  } else {
    DrawAlphaMaskClipped(mask->alpha.data(), mask->width, mask->height, x, y, color);
  }
}

void Canvas::DrawIconCentered(text::Icon icon, Rect bounds, int pixel_size, Color color,
                              text::IconVariant variant) {
  if (color.a == 0 || bounds.Empty()) return;
  auto mask = GetIconMask(icon, pixel_size, variant);
  const int x = bounds.x + (bounds.w - mask->ink_width) / 2 - mask->ink_left;
  const int y = bounds.y + (bounds.h - mask->ink_height) / 2 - mask->ink_top;
  const Rect dst{x, y, mask->width, mask->height};
  const Rect clipped = dst.Intersect(ClipRect());
  if (clipped.Empty()) return;
  if (mask->surface && clipped.x == x && clipped.y == y && clipped.w == mask->width &&
      clipped.h == mask->height) {
    gr_color(color.r, color.g, color.b, color.a);
    gr_texticon(x, y, mask->surface.get());
  } else {
    DrawAlphaMaskClipped(mask->alpha.data(), mask->width, mask->height, x, y, color);
  }
}

void Canvas::DrawIconGradientCentered(text::Icon icon, Rect bounds, int pixel_size,
                                      Color start_color, Color mid_color, Color end_color,
                                      text::IconVariant variant) {
  if (bounds.Empty()) return;
  auto mask = GetIconMask(icon, pixel_size, variant);
  const int x = bounds.x + (bounds.w - mask->ink_width) / 2 - mask->ink_left;
  const int y = bounds.y + (bounds.h - mask->ink_height) / 2 - mask->ink_top;
  const Rect dst{x, y, mask->width, mask->height};
  const Rect clipped = dst.Intersect(ClipRect());
  if (clipped.Empty()) return;

  auto row_surface = GRSurface::Create(clipped.w, 1, clipped.w, 1);
  if (!row_surface) return;

  auto lerp_u8 = [](uint8_t a, uint8_t b, float t) -> uint8_t {
    return static_cast<uint8_t>(std::lround(a + (b - a) * t));
  };

  const int src_x0 = clipped.x - x;
  const int src_y0 = clipped.y - y;
  const float denom = static_cast<float>(std::max(1, mask->ink_height - 1));
  for (int row = 0; row < clipped.h; ++row) {
    const int sy = src_y0 + row;
    const uint8_t* src_row = mask->alpha.data() + static_cast<size_t>(sy) * mask->width + src_x0;
    std::copy(src_row, src_row + clipped.w, row_surface->data());

    const float t = std::clamp(static_cast<float>(sy - mask->ink_top) / denom, 0.0f, 1.0f);
    const Color c0 = t < 0.5f ? start_color : mid_color;
    const Color c1 = t < 0.5f ? mid_color : end_color;
    const float local_t = t < 0.5f ? (t * 2.0f) : ((t - 0.5f) * 2.0f);
    gr_color(lerp_u8(c0.r, c1.r, local_t), lerp_u8(c0.g, c1.g, local_t),
             lerp_u8(c0.b, c1.b, local_t), lerp_u8(c0.a, c1.a, local_t));
    gr_texticon(clipped.x, clipped.y + row, row_surface.get());
  }
}

void Canvas::DrawAlphaMask(const uint8_t* alpha, int width, int height, int x, int y, Color color) {
  DrawAlphaMaskClipped(alpha, width, height, x, y, color);
}

}  // namespace recovery_ui::ui
