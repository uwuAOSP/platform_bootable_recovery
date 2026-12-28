#!/usr/bin/env python3
# SPDX-FileCopyrightText: The uwuAOSP Project
# SPDX-License-Identifier: Apache-2.0
"""Generate compact static ASCII glyph atlases for Recovery UI fonts.

Requires Pillow on the development host only. Recovery consumes the generated
C++ header and does not load TTF files or a font rasterizer at runtime.
"""

import argparse
import hashlib
import io
import json
import subprocess
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parent
DEFAULT_OUT = ROOT.parents[1] / "recovery_ui/include/recovery_ui"
SIZE = 96

FONTS = {
    "GoogleSansFlex": "c31a482fbecbf2e07e6890134d20078723aadf732c9b9c6c9a44f86f8265b6fe",
    "Outfit": "fc7287273e66929776e2ba54f144fe699080bec29f61bf649d70d871468aeade",
}

STATIC_MONO_FONTS = {
    "JetBrainsMono": {
        "Regular": ("JetBrainsMono.ttf", "f2a5ea6cfab397445ffab00c0370927b66d61e560a05db5db271b42006381c1a"),
        "Bold": ("JetBrainsMonoBold.ttf", "f799fc4b215c7b7254bf6cee51c0bce122ac684b53b46fd3cb83d408a0ccf385"),
    },
}

# Curated Powerline / Nerd Font glyphs baked into JetBrainsMono for terminal prompts.
MONO_EXTRA_CODEPOINTS = [
    0x03BB,  # λ
    0x276F,  # ❯
    0x279C,  # ➜
    0xE0B0,  #  Powerline right solid triangle
    0xE0B1,  #  Powerline right thin divider
    0xE0B4,  #  Powerline right rounded cap
    0xE0B6,  #  Powerline left rounded cap
    0xE795,  #  Terminal
    0xF00C,  #  Check
    0xF00D,  #  Cross
    0xF07B,  #  Folder
    0xF0E7,  #  Root lightning
    0xF17B,  #  Android
    0xF17C,  #  Linux
]

SYMBOL_FONT_SHA256 = "a7bef8ca51a2f44bf088a91065077d6469558eee73d671aea26cbf2ebe8ab608"
SYMBOLS = {
    "Back": 58820,
    "Chevron": 58828,
    "Android": 59481,
    "Chip": 58125,
    "Refresh": 61523,
    "Settings": 59576,
    "Terminal": 60302,
    "Storage": 57819,
    "Warning": 61571,
    "Install": 62157,
    "Trash": 59694,
    "Power": 63687,
    "BatteryEmpty": 62221,
    "Battery1": 62220,
    "Battery2": 62219,
    "Battery3": 62218,
    "Battery4": 62217,
    "Battery5": 62216,
    "Battery6": 62215,
    "BatteryFull": 62212,
    "BatteryCharging20": 1048382,
    "BatteryCharging30": 1048381,
    "BatteryCharging50": 1048380,
    "BatteryCharging60": 1048379,
    "BatteryCharging80": 1048378,
    "BatteryChargingFull": 1048377,
}

SVG_SYMBOLS = [
    ("FolderZip", "folder_zip"),
    ("Folder", "folder"),
    ("Schedule", "schedule"),
    ("Description", "description"),
]


def append_glyph_data(output, prefix, font, codepoints, extra_svg_paths=()):
    blob = bytearray()
    glyphs = []
    for codepoint in codepoints:
        character = chr(codepoint)
        left, top, right, bottom = font.getbbox(character, anchor="ls")
        width, height = right - left, bottom - top
        mask = Image.new("L", (max(1, width), max(1, height)))
        if width and height:
            ImageDraw.Draw(mask).text(
                (-left, -top), character, font=font, fill=255, anchor="ls"
            )
        pixels = mask.tobytes() if width and height else b""

        offset = len(blob)
        pos = 0
        while pos < len(pixels):
            end = pos + 1
            while end < len(pixels) and pixels[end] == pixels[pos] and end - pos < 255:
                end += 1
            blob.extend((end - pos, pixels[pos]))
            pos = end

        advance = round(font.getlength(character) * 64)
        glyphs.append((offset, len(blob) - offset, width, height, left, top, advance))

    for svg_path in extra_svg_paths:
        png_bytes = subprocess.check_output(
            ["rsvg-convert", "-w", str(SIZE), "-h", str(SIZE), str(svg_path)]
        )
        img = Image.open(io.BytesIO(png_bytes)).convert("RGBA")
        alpha = img.getchannel("A")
        bbox = alpha.getbbox()
        if bbox:
            left, top, right, bottom = bbox
            cropped = alpha.crop(bbox)
            width, height = right - left, bottom - top
            pixels = cropped.tobytes()
            # Align SVG top relative to the 96px em baseline (ascent ~= 80).
            glyph_top = top - 80
        else:
            left, glyph_top, width, height, pixels = 0, 0, 0, 0, b""

        offset = len(blob)
        pos = 0
        while pos < len(pixels):
            end = pos + 1
            while end < len(pixels) and pixels[end] == pixels[pos] and end - pos < 255:
                end += 1
            blob.extend((end - pos, pixels[pos]))
            pos = end

        glyphs.append((offset, len(blob) - offset, width, height, left, glyph_top, SIZE * 64))

    output.append(f"inline constexpr uint8_t k{prefix}Data[] = {{")
    output.extend(
        ",".join(str(value) for value in blob[pos : pos + 32]) + ","
        for pos in range(0, len(blob), 32)
    )
    output.extend(["};", f"inline constexpr Glyph k{prefix}[{len(glyphs)}] = {{"])
    output.extend("{" + ",".join(map(str, glyph)) + "}," for glyph in glyphs)
    output.append("};")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = parser.parse_args()

    output = [
        "// SPDX-FileCopyrightText: 2015 The Google Sans Flex Authors",
        "// SPDX-FileCopyrightText: 2021 The Outfit Project Authors",
        "// SPDX-FileCopyrightText: 2020 Google LLC",
        "// SPDX-License-Identifier: Apache-2.0 AND OFL-1.1",
        "// Generated by tools/recovery_ui/generate_fonts.py; do not edit.",
        "#pragma once",
        "#include <cstdint>",
        "namespace recovery_ui::text::fontdata {",
        "struct Glyph { uint32_t offset, length; uint16_t width, height; int16_t left, top; uint16_t advance; };",
        f"inline constexpr int kSourceSize = {SIZE};",
    ]

    for family, expected_hash in FONTS.items():
        source = ROOT / "fonts" / f"{family}.ttf"
        actual_hash = hashlib.sha256(source.read_bytes()).hexdigest()
        if actual_hash != expected_hash:
            raise SystemExit(f"{source.name}: SHA-256 mismatch ({actual_hash})")

        weights = (
            (("Regular", 400, 0, 24), ("Medium", 500, 100, 36), ("Bold", 700, 0, 24))
            if family == "GoogleSansFlex"
            else (("Regular", 400, 0, 24), ("Bold", 700, 0, 24))
        )
        for style, weight, roundness, optical in weights:
            font = ImageFont.truetype(str(source), SIZE, layout_engine=ImageFont.Layout.BASIC)
            axes = font.get_variation_axes()
            values = []
            for axis in axes:
                name = axis["name"].lower()
                if b"weight" in name:
                    value = weight
                elif b"optical" in name:
                    value = optical
                elif b"round" in name:
                    value = roundness
                else:
                    value = axis["default"]
                values.append(max(axis["minimum"], min(axis["maximum"], value)))
            font.set_variation_by_axes(values)
            ascent, descent = font.getmetrics()
            output.extend(
                [
                    f"inline constexpr int k{family}{style}Ascent = {ascent};",
                    f"inline constexpr int k{family}{style}Descent = {descent};",
                ]
            )

            append_glyph_data(output, f"{family}{style}", font, range(32, 127))

    for family, styles in STATIC_MONO_FONTS.items():
        for style, (filename, expected_hash) in styles.items():
            source = ROOT / "fonts" / filename
            actual_hash = hashlib.sha256(source.read_bytes()).hexdigest()
            if actual_hash != expected_hash:
                raise SystemExit(f"{source.name}: SHA-256 mismatch ({actual_hash})")
            font = ImageFont.truetype(str(source), SIZE, layout_engine=ImageFont.Layout.BASIC)
            ascent, descent = font.getmetrics()
            output.extend(
                [
                    f"inline constexpr int k{family}{style}Ascent = {ascent};",
                    f"inline constexpr int k{family}{style}Descent = {descent};",
                ]
            )
            append_glyph_data(
                output, f"{family}{style}", font, [*range(32, 127), *MONO_EXTRA_CODEPOINTS]
            )
        output.append(
            f"inline constexpr uint32_t k{family}ExtraCodepoints[] = {{"
            + ",".join(f"0x{cp:X}" for cp in MONO_EXTRA_CODEPOINTS)
            + "};"
        )
        output.append(
            f"inline constexpr int k{family}ExtraCount = {len(MONO_EXTRA_CODEPOINTS)};"
        )

    symbol_source = ROOT / "fonts" / "MaterialSymbolsRounded.ttf"
    symbol_hash = hashlib.sha256(symbol_source.read_bytes()).hexdigest()
    if symbol_hash != SYMBOL_FONT_SHA256:
        raise SystemExit(f"{symbol_source.name}: SHA-256 mismatch ({symbol_hash})")
    symbols = ImageFont.truetype(
        str(symbol_source), SIZE, layout_engine=ImageFont.Layout.BASIC
    )
    for style, filled in (("Outlined", False), ("Filled", True)):
        values = []
        for axis in symbols.get_variation_axes():
            name = axis["name"].lower()
            value = 400 if b"weight" in name else 24 if b"optical" in name else filled if b"fill" in name else axis["default"]
            values.append(max(axis["minimum"], min(axis["maximum"], value)))
        symbols.set_variation_by_axes(values)
        ascent, descent = symbols.getmetrics()
        output.extend(
            [f"inline constexpr int kSymbols{style}Ascent = {ascent};",
             f"inline constexpr int kSymbols{style}Descent = {descent};"]
        )
        svg_suffix = "_fill1.svg" if filled else ".svg"
        svg_paths = [ROOT / "fonts/symbols" / f"{slug}{svg_suffix}" for _, slug in SVG_SYMBOLS]
        append_glyph_data(
            output, f"Symbols{style}", symbols, [*SYMBOLS.values()], extra_svg_paths=svg_paths
        )
    output.append(f"inline constexpr int kSymbolCount = {len(SYMBOLS) + len(SVG_SYMBOLS)};")

    output.extend(["}  // namespace recovery_ui::text::fontdata", ""])
    target = args.out / "font_data.h"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text("\n".join(output), encoding="utf-8")
    print(f"Generated {target} ({target.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
