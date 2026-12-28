/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/font.h"

#include <algorithm>
#include <cmath>

#include "recovery_ui/font_data.h"

namespace recovery_ui::text {
namespace {

using fontdata::Glyph;

struct FaceData {
  const Glyph* glyphs;
  const uint8_t* bitmap;
  int ascent;
  int descent;
  const uint32_t* extra_codepoints = nullptr;
  int extra_count = 0;
};

FaceData GetFace(Typeface typeface, Weight weight) {
  const bool bold = weight == Weight::kBold;
  if (typeface == Typeface::kJetBrainsMono) {
    return bold ? FaceData{fontdata::kJetBrainsMonoBold, fontdata::kJetBrainsMonoBoldData,
                           fontdata::kJetBrainsMonoBoldAscent,
                           fontdata::kJetBrainsMonoBoldDescent,
                           fontdata::kJetBrainsMonoExtraCodepoints,
                           fontdata::kJetBrainsMonoExtraCount}
                : FaceData{fontdata::kJetBrainsMonoRegular, fontdata::kJetBrainsMonoRegularData,
                           fontdata::kJetBrainsMonoRegularAscent,
                           fontdata::kJetBrainsMonoRegularDescent,
                           fontdata::kJetBrainsMonoExtraCodepoints,
                           fontdata::kJetBrainsMonoExtraCount};
  }
  if (typeface == Typeface::kOutfit) {
    return bold ? FaceData{fontdata::kOutfitBold, fontdata::kOutfitBoldData,
                           fontdata::kOutfitBoldAscent, fontdata::kOutfitBoldDescent}
                : FaceData{fontdata::kOutfitRegular, fontdata::kOutfitRegularData,
                           fontdata::kOutfitRegularAscent, fontdata::kOutfitRegularDescent};
  }
  if (weight == Weight::kMedium) {
    return FaceData{fontdata::kGoogleSansFlexMedium, fontdata::kGoogleSansFlexMediumData,
                    fontdata::kGoogleSansFlexMediumAscent,
                    fontdata::kGoogleSansFlexMediumDescent};
  }
  return bold ? FaceData{fontdata::kGoogleSansFlexBold, fontdata::kGoogleSansFlexBoldData,
                         fontdata::kGoogleSansFlexBoldAscent,
                         fontdata::kGoogleSansFlexBoldDescent}
              : FaceData{fontdata::kGoogleSansFlexRegular,
                         fontdata::kGoogleSansFlexRegularData,
                         fontdata::kGoogleSansFlexRegularAscent,
                         fontdata::kGoogleSansFlexRegularDescent};
}

uint32_t NextCodepoint(std::string_view text, size_t* position) {
  if (*position >= text.size()) return 0;
  const auto first = static_cast<uint8_t>(text[(*position)++]);
  if (first < 0x80) return first;

  const int continuation_count = first >= 0xc2 && first <= 0xdf ? 1
                                 : first >= 0xe0 && first <= 0xef ? 2
                                 : first >= 0xf0 && first <= 0xf4 ? 3
                                                                    : 0;
  if (continuation_count == 0 || *position + continuation_count > text.size()) return '?';

  uint32_t codepoint = first & ((1u << (6 - continuation_count)) - 1);
  for (int i = 0; i < continuation_count; ++i) {
    const auto next = static_cast<uint8_t>(text[*position + i]);
    if ((next & 0xc0) != 0x80) return '?';
    codepoint = (codepoint << 6) | (next & 0x3f);
  }
  *position += continuation_count;

  if ((continuation_count == 1 && codepoint < 0x80) ||
      (continuation_count == 2 && codepoint < 0x800) ||
      (continuation_count == 3 && codepoint < 0x10000) || codepoint > 0x10ffff ||
      (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
    return '?';
  }
  return codepoint;
}

const Glyph& GetGlyph(const FaceData& face, uint32_t codepoint) {
  if (codepoint >= 32 && codepoint <= 126) {
    return face.glyphs[codepoint - 32];
  }
  if (face.extra_codepoints != nullptr) {
    for (int i = 0; i < face.extra_count; ++i) {
      if (face.extra_codepoints[i] == codepoint) {
        return face.glyphs[(127 - 32) + i];
      }
    }
  }
  return face.glyphs['?' - 32];
}

double Scale(int pixel_size) {
  return static_cast<double>(std::max(1, pixel_size)) / fontdata::kSourceSize;
}

uint8_t SampleScaled(const std::vector<uint8_t>& mask, int src_w, int src_h, int x, int y,
                     double scale) {
  auto sample = [&](int sx, int sy) -> double {
    if (sx < 0 || sy < 0 || sx >= src_w || sy >= src_h) return 0.0;
    return mask[static_cast<size_t>(sy) * src_w + sx];
  };

  if (scale < 1.0) {
    // Area-averaged box filter prevents pixel skipping and uneven strokes on small text/icons.
    const double x0 = x / scale;
    const double x1 = (x + 1) / scale;
    const double y0 = y / scale;
    const double y1 = (y + 1) / scale;
    const int ix0 = std::max(0, static_cast<int>(std::floor(x0)));
    const int ix1 = std::min(src_w - 1, static_cast<int>(std::ceil(x1)) - 1);
    const int iy0 = std::max(0, static_cast<int>(std::floor(y0)));
    const int iy1 = std::min(src_h - 1, static_cast<int>(std::ceil(y1)) - 1);

    const double area = (x1 - x0) * (y1 - y0);
    if (area <= 0.0 || ix0 > ix1 || iy0 > iy1) return 0;

    double sum = 0.0;
    for (int sy = iy0; sy <= iy1; ++sy) {
      const double wy = std::min(y1, static_cast<double>(sy + 1)) -
                        std::max(y0, static_cast<double>(sy));
      if (wy <= 0.0) continue;
      for (int sx = ix0; sx <= ix1; ++sx) {
        const double wx = std::min(x1, static_cast<double>(sx + 1)) -
                          std::max(x0, static_cast<double>(sx));
        if (wx <= 0.0) continue;
        sum += sample(sx, sy) * wx * wy;
      }
    }
    return static_cast<uint8_t>(std::clamp(std::lround(sum / area), 0L, 255L));
  }

  const double sx = (x + 0.5) / scale - 0.5;
  const double sy = (y + 0.5) / scale - 0.5;
  const int ix = static_cast<int>(std::floor(sx));
  const int iy = static_cast<int>(std::floor(sy));
  const double ax = sx - ix;
  const double ay = sy - iy;
  const double upper = sample(ix, iy) * (1.0 - ax) + sample(ix + 1, iy) * ax;
  const double lower = sample(ix, iy + 1) * (1.0 - ax) + sample(ix + 1, iy + 1) * ax;
  return static_cast<uint8_t>(
      std::clamp(std::lround(upper * (1.0 - ay) + lower * ay), 0L, 255L));
}

}  // namespace

int Measure(std::string_view text, int pixel_size, Typeface typeface, Weight weight) {
  const FaceData face = GetFace(typeface, weight);
  int64_t advance = 0;
  for (size_t position = 0; position < text.size();) {
    advance += GetGlyph(face, NextCodepoint(text, &position)).advance;
  }
  return static_cast<int>(std::ceil(advance * Scale(pixel_size) / 64.0));
}

int LineHeight(int pixel_size, Typeface typeface, Weight weight) {
  const FaceData face = GetFace(typeface, weight);
  return static_cast<int>(std::ceil((face.ascent + face.descent) * Scale(pixel_size)));
}

Bitmap Rasterize(std::string_view text, int pixel_size, Typeface typeface, Weight weight) {
  const FaceData face = GetFace(typeface, weight);
  const double scale = Scale(pixel_size);
  Bitmap result{std::max(1, Measure(text, pixel_size, typeface, weight) + 2),
                LineHeight(pixel_size, typeface, weight), {}};
  result.alpha.resize(static_cast<size_t>(result.width) * result.height);

  double cursor = 0;
  for (size_t position = 0; position < text.size();) {
    const Glyph& glyph = GetGlyph(face, NextCodepoint(text, &position));
    const uint8_t* encoded = face.bitmap + glyph.offset;
    std::vector<uint8_t> mask;
    mask.reserve(static_cast<size_t>(glyph.width) * glyph.height);
    for (uint32_t index = 0; index < glyph.length; index += 2) {
      mask.insert(mask.end(), encoded[index], encoded[index + 1]);
    }

    const int left = static_cast<int>(std::lround(cursor + glyph.left * scale));
    const int top = static_cast<int>(std::lround((face.ascent + glyph.top) * scale));
    const int width = static_cast<int>(std::ceil(glyph.width * scale));
    const int height = static_cast<int>(std::ceil(glyph.height * scale));

    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const int dx = left + x;
        const int dy = top + y;
        if (dx < 0 || dy < 0 || dx >= result.width || dy >= result.height) continue;

        const uint8_t alpha = SampleScaled(mask, glyph.width, glyph.height, x, y, scale);
        auto& destination = result.alpha[static_cast<size_t>(dy) * result.width + dx];
        destination = std::max(destination, alpha);
      }
    }
    cursor += glyph.advance * scale / 64.0;
  }
  return result;
}

Bitmap RasterizeIcon(Icon icon, int pixel_size, IconVariant variant) {
  const bool filled = variant == IconVariant::kFilled;
  const Glyph* glyphs = filled ? fontdata::kSymbolsFilled : fontdata::kSymbolsOutlined;
  const uint8_t* bitmap = filled ? fontdata::kSymbolsFilledData : fontdata::kSymbolsOutlinedData;
  const int ascent = filled ? fontdata::kSymbolsFilledAscent : fontdata::kSymbolsOutlinedAscent;
  const int descent = filled ? fontdata::kSymbolsFilledDescent : fontdata::kSymbolsOutlinedDescent;
  const size_t index = static_cast<size_t>(icon);
  if (index >= fontdata::kSymbolCount) return {1, 1, {0}};

  const Glyph& glyph = glyphs[index];
  const double scale = Scale(pixel_size);
  Bitmap result{std::max(1, static_cast<int>(std::ceil(glyph.advance * scale / 64.0)) + 2),
                static_cast<int>(std::ceil((ascent + descent) * scale)), {}};
  result.alpha.resize(static_cast<size_t>(result.width) * result.height);

  const uint8_t* encoded = bitmap + glyph.offset;
  std::vector<uint8_t> mask;
  mask.reserve(static_cast<size_t>(glyph.width) * glyph.height);
  for (uint32_t position = 0; position < glyph.length; position += 2) {
    mask.insert(mask.end(), encoded[position], encoded[position + 1]);
  }

  const int left = static_cast<int>(std::lround(glyph.left * scale));
  const int top = static_cast<int>(std::lround((ascent + glyph.top) * scale));
  const int width = static_cast<int>(std::ceil(glyph.width * scale));
  const int height = static_cast<int>(std::ceil(glyph.height * scale));

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const int dx = left + x;
      const int dy = top + y;
      if (dx < 0 || dy < 0 || dx >= result.width || dy >= result.height) continue;

      result.alpha[static_cast<size_t>(dy) * result.width + dx] =
          SampleScaled(mask, glyph.width, glyph.height, x, y, scale);
    }
  }
  return result;
}

}  // namespace recovery_ui::text
