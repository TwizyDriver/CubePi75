#!/usr/bin/env python3
"""Erzeugt anim/emblem.h: das CubePi75-Logo (isometrischer LED-Wuerfel, 8x8 Punkte je Flaeche) als 40x40-Bild fuer die Sand-Animation.
'#' = Hindernis (Sand weicht aus), '.' = frei; dazu die Farbe jedes Pixels. Aufruf (im Ordner pitest): python3 tools/make_emblem.py
Gleiche Geometrie und Helligkeitsstufen wie das Logo (logo/make_logo.py)."""
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "logo"))
import make_logo as ml

N = ml.N
SIZE = 40
S = 19.0            # Kantenlaenge im 40x40-Bild: Sechseck 38 hoch, rund 33 breit
GAIN = 0.55         # Helligkeit des Emblems (Sand soll heller bleiben)
GAP = 0.0           # Anteil der Punktflaeche am Rand, der dunkel bleibt (bei nur ~2,4 Pixeln je Punkt waeren Rasterlinien nur Rauschen)
FLOOR = 0.40        # dunkelste Punkte nicht unter diese Helligkeit (sonst ist der Rand des Logos nicht zu sehen)
PLATE = (0x12, 0x17, 0x20)
EDGE = (0x0B, 0x0E, 0x13)


def solve(face, px, py):
    (ox, oy), (ax, ay), (bx, by) = ml.face_frame(face, S)
    dx, dy = px - ox, py - oy
    det = ax * by - ay * bx
    u = (dx * by - dy * bx) / det
    v = (ax * dy - ay * dx) / det
    return u, v


def pixel(px, py):
    """Farbe des Logos an der Stelle (px, py) relativ zur vorderen Ecke, oder None ausserhalb."""
    for face in ("top", "left", "right"):
        u, v = solve(face, px, py)
        if 0 <= u < 1 and 0 <= v < 1:
            lv = LV[face]
            i, j = int(u * N), int(v * N)
            fu, fv = u * N - i, v * N - j
            if min(fu, 1 - fu, fv, 1 - fv) < GAP:
                col = PLATE
            else:
                k = lv[(i, j)]
                col = ml.mix(ml.OFF, ml.FACE_COL[face], FLOOR + (1 - FLOOR) * ml.LEVELS[k])
            return col
    return None


LV = {f: ml.levels_for(f) for f in ("top", "left", "right")}


def main():
    rows, rgb = [], []
    for y in range(SIZE):
        r, c = "", []
        for x in range(SIZE):
            col = pixel(x + 0.5 - SIZE / 2, y + 0.5 - SIZE / 2)
            if col is None:
                r += "."
                c.append((0, 0, 0))
            else:
                r += "#"
                c.append(tuple(int(round(min(255, v * GAIN))) for v in col))
        rows.append(r)
        rgb.append(c)
    out = ["// Automatisch erzeugt von tools/make_emblem.py (CubePi75-Logo, nicht von Hand aendern). '#' = Hindernis (Sand kann dort nicht liegen), '.' = frei.",
           "// 40x40, aufrecht in Weltrichtung (oben = oben), auf jeder Wuerfelflaeche in der Mitte. kEmblemRgb: Farbe jedes Hindernis-Pixels.",
           "#pragma once", "#include <cstdint>", "", "namespace cube {", "constexpr int kEmblemN = %d;" % SIZE,
           "constexpr const char *kEmblem[kEmblemN] = {"]
    out += ['    "%s",' % r for r in rows]
    out += ["};", "constexpr uint8_t kEmblemRgb[kEmblemN][kEmblemN][3] = {"]
    for y in range(SIZE):
        out.append("    {" + ",".join("{%d,%d,%d}" % c for c in rgb[y]) + "},")
    out += ["};", "}  // namespace cube", ""]
    path = os.path.join(HERE, "..", "anim", "emblem.h")
    open(path, "w").write("\n".join(out))
    # Vorschau (8x vergroessert), nur wenn PIL da ist
    try:
        from PIL import Image
        im = Image.new("RGB", (SIZE, SIZE), (8, 8, 8))
        for y in range(SIZE):
            for x in range(SIZE):
                if rows[y][x] == "#":
                    im.putpixel((x, y), rgb[y][x])
        prev = os.path.join(HERE, "emblem_preview.png")
        im.resize((SIZE * 12, SIZE * 12), Image.NEAREST).save(prev)
        print("Vorschau:", prev)
    except Exception as e:
        print("keine Vorschau:", e)
    print("geschrieben:", path, "- Hindernis-Pixel:", sum(r.count("#") for r in rows))


if __name__ == "__main__":
    main()
