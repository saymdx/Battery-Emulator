#!/usr/bin/env python3
"""Writes the fonts of the I2C display, Software/src/devboard/display/screen_fonts.h, from BDF files.

    python tools/make_display_fonts.py <directory with the .bdf files>

The files are those of https://github.com/olikraus/u8g2/tree/master/tools/font/bdf. Only needed to change the fonts.
"""
import os
import sys

UKRAINIAN = "АБВГҐДЕЄЖЗИІЇЙКЛМНОПРСТУФХЦЧШЩЬЮЯабвгґдеєжзиіїйклмнопрстуфхцчшщьюя°·"
ALL = "".join(map(chr, range(32, 127))) + UKRAINIAN
FONTS = [("small", "5x8", ALL), ("text", "6x10", ALL), ("bold", "7x13B", ALL),
         ("medium", "helvB14", "0123456789.,%-+"), ("large", "helvB24", "0123456789")]
ADOBE = """   Copyright 1984-1989, 1994 Adobe Systems Incorporated.
   Copyright 1988, 1994 Digital Equipment Corporation.

   Adobe is a trademark of Adobe Systems Incorporated which may be registered in certain jurisdictions.
   Permission to use these trademarks is hereby granted only in association with the images described in this file.

   Permission to use, copy, modify, distribute and sell this software and its documentation for any purpose and
   without fee is hereby granted, provided that the above copyright notices appear in all copies and that both those
   copyright notices and this permission notice appear in supporting documentation, and that the names of Adobe
   Systems and Digital Equipment Corporation not be used in advertising or publicity pertaining to distribution of
   the software without specific, written prior permission. Adobe Systems and Digital Equipment Corporation make no
   representations about the suitability of this software for any purpose. It is provided "as is" without express or
   implied warranty."""


def read_bdf(path):
    glyphs, code, rows = {}, None, None
    for line in open(path, encoding="latin1"):
        word = line.split()
        if not word:
            continue
        if word[0] == "ENCODING":
            code = int(word[1])
        elif word[0] == "DWIDTH":
            advance = int(word[1])
        elif word[0] == "BBX":
            box = list(map(int, word[1:5]))
        elif word[0] == "BITMAP":
            rows = []
        elif word[0] == "ENDCHAR":
            glyphs[code] = (advance, box, rows)
            rows = None
        elif rows is not None:
            rows.append(int((word[0] + "000")[:4], 16))  # Left bit first in 16 bits, wider than any glyph taken here
    return glyphs


def trimmed(advance, box, rows):
    """Without the empty rows above and below."""
    width, _, x, y = box
    while rows and rows[-1] == 0:
        rows, y = rows[:-1], y + 1
    while rows and rows[0] == 0:
        rows = rows[1:]
    return advance, width, x, y, rows


def main():
    out = ["// Written by tools/make_display_fonts.py - do not edit.\n",
           "/* Fonts of the I2C display. 5x8, 6x10 and 7x13B are the public domain X11 misc-fixed fonts, the big digits are",
           "   Helvetica Bold of the X11 distribution:\n", ADOBE + " */\n",
           "#ifndef SCREEN_FONTS_H\n#define SCREEN_FONTS_H\n", "#include <stdint.h>\n",
           "struct ScreenGlyph {", "  uint16_t code;", "  uint16_t offset;  // Of its rows, two bytes each when wider than 8",
           "  uint8_t advance, width, height;", "  int8_t x, y;  // Of the lower left corner, from the baseline", "};\n",
           "struct ScreenFont {", "  const ScreenGlyph* glyphs;  // By code", "  uint16_t count;", "  const uint8_t* rows;", "};\n"]
    for name, bdf, chars in FONTS:
        glyphs = read_bdf(os.path.join(sys.argv[1], bdf + ".bdf"))
        data, table = [], []
        for char in sorted(set(chars)):
            advance, width, x, y, rows = trimmed(*glyphs[ord(char)])
            if char in ".:" and name in ("small", "text", "bold"):  # The original points look like little plus signs
                x, y, width = advance // 2 - 1, 0, 2
                rows = [0xC000] * 2 if char == "." else [0xC000, 0xC000, 0, 0, 0xC000, 0xC000]
            table.append(f"    {{0x{ord(char):04X}, {len(data)}, {advance}, {width}, {len(rows)}, {x}, {y}}},")
            for row in rows:
                data.append(row >> 8)
                if width > 8:
                    data.append(row & 0xFF)
        out.append(f"static const uint8_t {name}_rows[] = {{  // {bdf}")
        out += ["    " + ", ".join(f"0x{b:02X}" for b in data[i:i + 18]) + "," for i in range(0, len(data), 18)]
        out.append("};")
        out.append(f"static const ScreenGlyph {name}_glyphs[] = {{")
        out += table
        out.append("};")
        out.append(f"static const ScreenFont font_{name} = {{{name}_glyphs, {len(table)}, {name}_rows}};\n")
    out.append("#endif\n")
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    path = os.path.join(root, "Software", "src", "devboard", "display", "screen_fonts.h")
    open(path, "w", encoding="utf-8").write("\n".join(out))


main()
