/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <algorithm>
#include <cstdint>

namespace recovery_ui::ui {

struct Color {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
  uint8_t a = 255;

  constexpr Color WithAlpha(uint8_t alpha) const {
    return Color{r, g, b, alpha};
  }
};

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  constexpr bool Empty() const {
    return w <= 0 || h <= 0;
  }

  constexpr int Right() const {
    return x + w;
  }

  constexpr int Bottom() const {
    return y + h;
  }

  constexpr bool Contains(int px, int py) const {
    return px >= x && px < x + w && py >= y && py < y + h;
  }

  constexpr Rect Inset(int dx, int dy) const {
    return Rect{x + dx, y + dy, std::max(0, w - 2 * dx), std::max(0, h - 2 * dy)};
  }

  constexpr Rect Intersect(const Rect& other) const {
    const int nx = std::max(x, other.x);
    const int ny = std::max(y, other.y);
    const int nr = std::min(Right(), other.Right());
    const int nb = std::min(Bottom(), other.Bottom());
    return Rect{nx, ny, std::max(0, nr - nx), std::max(0, nb - ny)};
  }
};

struct CornerRadii {
  int tl = 0;
  int tr = 0;
  int br = 0;
  int bl = 0;

  static constexpr CornerRadii Uniform(int r) {
    return CornerRadii{r, r, r, r};
  }

  static constexpr CornerRadii Top(int r) {
    return CornerRadii{r, r, 0, 0};
  }

  // Material 3 Expressive grouped list item radii: larger outer corners, smaller inner corners.
  static constexpr CornerRadii Grouped(bool first, bool last, int outer, int inner) {
    return CornerRadii{
        first ? outer : inner,
        first ? outer : inner,
        last ? outer : inner,
        last ? outer : inner,
    };
  }
};

struct Theme {
  // Core dark surfaces.
  Color bg{17, 19, 21, 255};
  Color surface{34, 36, 38, 255};
  Color surface_elevated{44, 47, 50, 255};

  // Typography & brand.
  Color text_primary{240, 240, 242, 255};
  Color text_secondary{158, 160, 166, 255};
  Color brand_title_white{255, 255, 255, 255};
  Color brand_accent{141, 227, 253, 255};
  Color primary{137, 180, 250, 255};  // Material 3 dark colorPrimary (#89B4FA)
  // Matches uwuCLI's uwuAOSP wordmark gradient: #8DE3FD -> #9BC3FB -> #BCDBFD.
  Color brand_gradient_start{141, 227, 253, 255};
  Color brand_gradient_mid{155, 195, 251, 255};
  Color brand_gradient_end{188, 219, 253, 255};

  // Home bento tonal cards.
  Color tile_install{59, 49, 80, 255};
  Color tile_terminal{36, 56, 62, 255};
  Color tile_power{38, 60, 50, 255};
  Color tile_reset{61, 40, 43, 255};

  // Status & interactive feedback.
  Color positive{16, 168, 91, 255};
  Color danger{224, 79, 95, 255};
  Color chevron_bg{255, 255, 255, 28};
  Color focus_ring{255, 255, 255, 190};
};

inline const Theme& DefaultTheme() {
  static constexpr Theme kTheme{};
  return kTheme;
}

}  // namespace recovery_ui::ui
