#!/usr/bin/env python3
"""Erzeugt glyph_data.h: Zeichenatlas fuer den Shader "matrix" (halbbreite Katakana, Ziffern, Symbole, gespiegelt wie im Film).
Aufruf: python3 tools/make_glyph_atlas.py [Schriftdatei.ttc] > glyph_data.h
Benoetigt Pillow und eine Schrift mit halbbreiten Katakana (Noto Sans CJK JP Bold, SIL Open Font License).
Der Atlas ist 8 x 8 Zeichen gross, jedes Zeichen 12 x 16 Pixel (Deckkraft 0..255), Zeichen 0 oben links."""
import sys
from PIL import Image, ImageDraw, ImageFont

FONT = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc"
CW, CH, COLS, ROWS = 12, 16, 8, 8
SS = 8  # Ueberabtastung

# halbbreite Katakana U+FF66..FF9D ohne die kleinen Zeichen U+FF67..FF6F (47), dazu Ziffern (10) und 7 Symbole = 64
kana = [chr(c) for c in range(0xFF66, 0xFF9E) if not 0xFF67 <= c <= 0xFF6F]
chars = kana + list("0123456789") + list(":.=*+-<")
assert len(chars) == COLS * ROWS, len(chars)

font = ImageFont.truetype(FONT, 14 * SS, index=0)
atlas = Image.new("L", (CW * COLS, CH * ROWS), 0)
for i, ch in enumerate(chars):
    big = Image.new("L", (40 * SS, 40 * SS), 0)
    ImageDraw.Draw(big).text((8 * SS, 4 * SS), ch, font=font, fill=255)
    bb = big.getbbox()
    g = big.crop(bb)
    # in ein Feld von 10 x 14 Pixeln einpassen (Seitenverhaeltnis bleibt), schmale Zeichen nicht aufblasen
    box_w, box_h = 10 * SS, 14 * SS
    s = min(box_w / g.width, box_h / g.height, 1.6)
    g = g.resize((max(1, round(g.width * s)), max(1, round(g.height * s))), Image.LANCZOS)
    cell = Image.new("L", (CW * SS, CH * SS), 0)
    cell.paste(g, ((CW * SS - g.width) // 2, (CH * SS - g.height) // 2))
    cell = cell.transpose(Image.FLIP_LEFT_RIGHT)  # gespiegelt wie im Film
    cell = cell.resize((CW, CH), Image.BOX)
    atlas.paste(cell, ((i % COLS) * CW, (i // COLS) * CH))

data = list(atlas.getdata())
print("// Erzeugt von tools/make_glyph_atlas.py (Noto Sans CJK JP Bold, SIL Open Font License). Nicht von Hand aendern.")
print("#pragma once\n#include <cstdint>\nnamespace glcube {")
print(f"constexpr int kGlyphCols = {COLS}, kGlyphRows = {ROWS}, kGlyphW = {CW}, kGlyphH = {CH};")
print(f"constexpr uint8_t kGlyphAtlas[{len(data)}] = {{")
for y in range(0, len(data), 24):
    print("  " + ",".join(str(v) for v in data[y:y + 24]) + ",")
print("};\n}  // namespace glcube")
