#!/usr/bin/env python3
"""Erzeugt das CubePi75-Logo (SVG, PNG, Android-Vektor, Web-Snippet) aus einer gemeinsamen Geometrie.
Aufruf: python3 make_logo.py   (im Ordner logo/, schreibt dort und in ../web_logo.inc und die Android-Dateien, wenn vorhanden)"""
import math, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SQ3 = math.sqrt(3) / 2
N = 8                                    # LEDs je Kantenlaenge
FACE_COL = {"top": (0xB0, 0x50, 0xFF), "left": (0x20, 0xC0, 0xFF), "right": (0xFF, 0x90, 0x30)}
OFF = (0x1E, 0x24, 0x30)                 # ausgeschaltete LED
PLATE = "#121720"
LEVELS = [0.10, 0.30, 0.52, 0.76, 1.0]
C_CUBE, C_PI, C_75 = "#E8EDF3", "#FF3D8B", "#FFB020"

# 5x7-Punktschrift (nur die gebrauchten Zeichen)
GLYPH = {
 "C": [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
 "u": [".....", ".....", "#...#", "#...#", "#...#", "#..##", ".##.#"],
 "b": ["#....", "#....", "#.##.", "##..#", "#...#", "##..#", "#.##."],
 "e": [".....", ".....", ".###.", "#...#", "#####", "#....", ".###."],
 "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
 "i": ["..#..", ".....", "..#..", "..#..", "..#..", "..#..", "..#.."],
 "7": ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
 "5": ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
}
WORD = [("C", C_CUBE), ("u", C_CUBE), ("b", C_CUBE), ("e", C_CUBE),
        ("P", C_PI), ("i", C_PI), ("7", C_75), ("5", C_75)]   # None = Zusatzluecke

def hexcol(c): return "#%02X%02X%02X" % tuple(int(round(x)) for x in c)
def mix(a, b, t): return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))

def hash01(a, b, c):
    h = (a * 73856093) ^ (b * 19349663) ^ (c * 83492791)
    h = (h ^ (h >> 13)) * 1274126177 & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0

def levels_for(face):
    """Helligkeitsstufe je LED (0..4): am vorderen Eckpunkt am hellsten, nach aussen schwaecher."""
    out = {}
    for j in range(N):
        for i in range(N):
            u, v = (i + .5) / N, (j + .5) / N
            if face == "top":    d = math.hypot(u, 1 - v)
            elif face == "left": d = math.hypot(1 - u, v)
            else:                d = math.hypot(u, v)
            lv = 1.12 - 0.80 * d + (hash01(i, j, ord(face[0])) - .5) * 0.34
            k = min(range(len(LEVELS)), key=lambda q: abs(LEVELS[q] - max(0, min(1, lv))))
            out[(i, j)] = k
    return out

def face_frame(face, s):
    """Ursprung O und Achsen A (u), B (v) der Flaeche, Mittelpunkt der Ecke C = (0,0)."""
    if face == "top":   return (-SQ3 * s, -.5 * s), (SQ3 * s, -.5 * s), (SQ3 * s, .5 * s)
    if face == "left":  return (-SQ3 * s, -.5 * s), (SQ3 * s, .5 * s), (0, s)
    return (0, 0), (SQ3 * s, -.5 * s), (0, s)

def f(x): return ("%.2f" % x).rstrip("0").rstrip(".")

# ---------------------------------------------------------------- SVG (Master/Web)
DOT = 0.092 / (N / 8)       # Punktgroesse in Flaecheneinheiten
STROKE = 0.02
def cube_svg_group(cx, cy, s, ids=False):
    parts = []
    for face in ("top", "left", "right"):
        (ox, oy), (ax, ay), (bx, by) = face_frame(face, s)
        lv = levels_for(face)
        inner = DOT - STROKE
        g = ['<g transform="matrix(%s %s %s %s %s %s)">' % (f(ax), f(ay), f(bx), f(by), f(cx + ox), f(cy + oy)),
             '<path fill="%s" d="M0 0h1v1H0z"/>' % PLATE]
        for k, L in enumerate(LEVELS):
            sub = []
            for j in range(N):
                for i in range(N):
                    if lv[(i, j)] == k:
                        sub.append("M%s %sh%sv%sh-%sz" % (f((i + .5) / N - inner / 2 + 0.0), f((j + .5) / N - inner / 2), f(inner), f(inner), f(inner)))
            if sub:
                col = hexcol(mix(OFF, FACE_COL[face], L))
                g.append('<path fill="%s" stroke="%s" stroke-width="%s" stroke-linejoin="round" d="%s"/>' % (col, col, f(STROKE), "".join(sub).replace("0.", ".")))
        g.append("</g>")
        parts.append("".join(g))
    # Kanten
    p = lambda x, y: "%s %s" % (f(cx + x), f(cy + y))
    parts.append('<path fill="none" stroke="#0B0E13" stroke-width="%s" stroke-linecap="round" stroke-linejoin="round" '
                 'd="M%s L%s M%s L%s M%s L%s"/>' % (f(s * .035), p(0, 0), p(-SQ3 * s, -.5 * s), p(0, 0), p(SQ3 * s, -.5 * s), p(0, 0), p(0, s)))
    return "".join(parts)

def word_cells():
    cells, col = [], 0
    for ch, colr in WORD:
        if ch is None:
            col += 1
            continue
        for r, row in enumerate(GLYPH[ch]):
            for c, x in enumerate(row):
                if x == "#": cells.append((col + c, r, colr))
        col += 6
    return cells, col - 1 + 1       # (Zellen, Spaltenzahl inkl. Zusatzluecken)

def word_svg(x0, y0, pitch, dark_text=None):
    cells, _ = word_cells()
    groups = {}
    for c, r, colr in cells:
        if dark_text and colr == C_CUBE: colr = dark_text
        groups.setdefault(colr, []).append("M%s %sh0" % (f(x0 + (c + .5) * pitch), f(y0 + (r + .5) * pitch)))
    return "".join('<path stroke="%s" stroke-width="%s" stroke-linecap="round" d="%s"/>' % (colr, f(pitch * .86), "".join(d)) for colr, d in groups.items())

def icon_svg(size=512):
    s = 200
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="%d" height="%d">'
            '<defs><linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#171C26"/><stop offset="1" stop-color="#0B0E13"/></linearGradient></defs>'
            '<rect width="512" height="512" rx="112" fill="url(#bg)"/>%s</svg>' % (size, size, cube_svg_group(256, 256, s)))

def lockup_svg(dark_text=None, bg=None):
    s, pitch = 60, 8.8
    cols = word_cells()[1]
    W = 14 + SQ3 * 2 * s + 30 + cols * pitch + 14
    H = 2 * s + 24
    cy = H / 2
    x_icon = 14 + SQ3 * s
    x_word = 14 + SQ3 * 2 * s + 30
    out = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %s %s" width="%s" height="%s">' % (f(W), f(H), f(W), f(H))
    if bg: out += '<rect width="100%%" height="100%%" fill="%s"/>' % bg
    out += cube_svg_group(x_icon, cy, s) + word_svg(x_word, cy - 3.5 * pitch, pitch, dark_text) + "</svg>"
    return out, W, H

# ---------------------------------------------------------------- Android Vector Drawable
def octagon(cx, cy, half, cut):
    h, c = half, cut
    return [(cx - h + c, cy - h), (cx + h - c, cy - h), (cx + h, cy - h + c), (cx + h, cy + h - c),
            (cx + h - c, cy + h), (cx - h + c, cy + h), (cx - h, cy + h - c), (cx - h, cy - h + c)]

def vd_cube_paths(cx, cy, s):
    out = []
    for face in ("top", "left", "right"):
        (ox, oy), (ax, ay), (bx, by) = face_frame(face, s)
        T = lambda u, v: (cx + ox + u * ax + v * bx, cy + oy + u * ay + v * by)
        pl = [T(0, 0), T(1, 0), T(1, 1), T(0, 1)]
        out.append('    <path android:fillColor="%s" android:pathData="M%s Z"/>' % (PLATE, " L".join("%s,%s" % (f(x), f(y)) for x, y in pl)))
        lv = levels_for(face)
        for k, L in enumerate(LEVELS):
            d = []
            for j in range(N):
                for i in range(N):
                    if lv[(i, j)] == k:
                        pts = [T(u, v) for u, v in octagon((i + .5) / N, (j + .5) / N, DOT / 2, DOT * .22)]
                        d.append("M" + " L".join("%s,%s" % (f(x), f(y)) for x, y in pts) + " Z")
            if d:
                out.append('    <path android:fillColor="%s" android:pathData="%s"/>' % (hexcol(mix(OFF, FACE_COL[face], L)).replace("#", "#FF"), " ".join(d)))
    ln = lambda x, y: "%s,%s" % (f(cx + x), f(cy + y))
    out.append('    <path android:strokeColor="#FF0B0E13" android:strokeWidth="%s" android:strokeLineCap="round" android:pathData="M%s L%s M%s L%s M%s L%s"/>'
               % (f(s * .035), ln(0, 0), ln(-SQ3 * s, -.5 * s), ln(0, 0), ln(SQ3 * s, -.5 * s), ln(0, 0), ln(0, s)))
    return out

def vd_word_paths(x0, y0, pitch, dark_text=None):
    cells, _ = word_cells()
    groups = {}
    r = pitch * .43
    for c, rr, colr in cells:
        if dark_text and colr == C_CUBE: colr = dark_text
        cx, cy = x0 + (c + .5) * pitch, y0 + (rr + .5) * pitch
        groups.setdefault(colr, []).append("M%s,%s a%s,%s 0 1,0 %s,0 a%s,%s 0 1,0 -%s,0 Z" % (f(cx - r), f(cy), f(r), f(r), f(2 * r), f(r), f(r), f(2 * r)))
    return ['    <path android:fillColor="%s" android:pathData="%s"/>' % (colr.replace("#", "#FF"), " ".join(d)) for colr, d in groups.items()]

def vd(width_dp, height_dp, vw, vh, paths):
    return ('<?xml version="1.0" encoding="utf-8"?>\n<vector xmlns:android="http://schemas.android.com/apk/res/android"\n'
            '    android:width="%sdp" android:height="%sdp" android:viewportWidth="%s" android:viewportHeight="%s">\n%s\n</vector>\n'
            % (f(width_dp), f(height_dp), f(vw), f(vh), "\n".join(paths)))

def startlogo_header():
    def rgb(c):
        return "{%d, %d, %d}" % tuple(int(round(x)) for x in (c if isinstance(c, tuple) else (int(c[1:3], 16), int(c[3:5], 16), int(c[5:7], 16))))
    out = ["// Erzeugt von logo/make_logo.py, nicht von Hand aendern. Daten fuer die Start-Animation (anim/startlogo.cpp).",
           "#pragma once", "#include <cstdint>", "namespace cube {", "namespace startlogo {",
           "// Helligkeitsstufe je LED (0..4) der drei Flaechen des Logo-Wuerfels: [Flaeche oben, links, rechts][Zeile j][Spalte i]",
           "static const uint8_t kLevel[3][8][8] = {"]
    for face in ("top", "left", "right"):
        lv = levels_for(face)
        out.append("  {" + ",".join("{" + ",".join(str(lv[(i, j)]) for i in range(N)) + "}" for j in range(N)) + "},")
    out.append("};")
    out.append("static const float kLevelValue[5] = {" + ", ".join(str(x) for x in LEVELS) + "};")
    out.append("static const uint8_t kFaceColor[3][3] = {" + ", ".join(rgb(FACE_COL[k]) for k in ("top", "left", "right")) + "};")
    out.append("static const uint8_t kOffColor[3] = " + rgb(OFF) + ";")
    out.append("struct Glyph { uint8_t row[7]; uint8_t rgb[3]; };  // row: Bit 4 = linke Spalte")
    def gl(ch, colr):
        rows = ["0x%02X" % sum((1 << (4 - c)) for c, x in enumerate(r) if x == "#") for r in GLYPH[ch]]
        return "{{" + ", ".join(rows) + "}, " + rgb(colr) + "}"
    glyphs = [(ch, c) for ch, c in WORD if ch]
    out.append("static const Glyph kWordA[4] = {" + ", ".join(gl(ch, c) for ch, c in glyphs[:4]) + "};  // " + "".join(ch for ch, _ in glyphs[:4]))
    out.append("static const Glyph kWordB[4] = {" + ", ".join(gl(ch, c) for ch, c in glyphs[4:]) + "};  // " + "".join(ch for ch, _ in glyphs[4:]))
    out += ["}  // namespace startlogo", "}  // namespace cube", ""]
    return "\n".join(out)

# ---------------------------------------------------------------- Ausgabe
def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as fh: fh.write(text)

def main():
    write(os.path.join(HERE, "cubepi75_icon.svg"), icon_svg())
    lk, W, H = lockup_svg()
    write(os.path.join(HERE, "cubepi75_logo.svg"), lk)                          # fuer dunklen Hintergrund
    write(os.path.join(HERE, "cubepi75_logo_hell.svg"), lockup_svg(dark_text="#18202B")[0])   # fuer hellen Hintergrund
    # Web-Schnipsel (Kopfzeile der Weboberflaeche): nur Logo mit Wortmarke, ohne Hintergrund
    web = lk
    write(os.path.join(HERE, "favicon.svg"), icon_svg(64))
    # C++-Header fuer die Weboberflaeche (Routen /logo.svg und /favicon.svg)
    hdr = ("// Erzeugt von logo/make_logo.py, nicht von Hand aendern.\n#pragma once\n"
           'static const char kLogoSvg[] = R"SVG(%s)SVG";\nstatic const char kFaviconSvg[] = R"SVG(%s)SVG";\n' % (lk, icon_svg(64)))
    write(os.path.join(HERE, "..", "web_logo.h"), hdr)
    # Daten fuer die Start-Animation auf dem Wuerfel (anim/startlogo_data.h)
    write(os.path.join(HERE, "..", "anim", "startlogo_data.h"), startlogo_header())
    # Android
    vs = 31.0
    fg = vd(108, 108, 108, 108, vd_cube_paths(54, 54, vs))
    write(os.path.join(HERE, "android", "ic_launcher_foreground.xml"), fg)
    pitch = 8.8; cols = word_cells()[1]
    s2 = 60
    Wd = 14 + SQ3 * 2 * s2 + 30 + cols * pitch + 14; Hd = 2 * s2 + 24
    lp = vd_cube_paths(14 + SQ3 * s2, Hd / 2, s2) + vd_word_paths(14 + SQ3 * 2 * s2 + 30, Hd / 2 - 3.5 * pitch, pitch)
    write(os.path.join(HERE, "android", "logo_lockup.xml"), vd(Wd / 3.2, Hd / 3.2, Wd, Hd, lp))
    # Start-Bildschirm der App: Wuerfel allein und Schriftzug allein
    write(os.path.join(HERE, "android", "logo_cube.xml"), vd(160, 160, 112, 112, vd_cube_paths(56, 56, 52)))
    wv, wh = cols * pitch, 7 * pitch
    write(os.path.join(HERE, "android", "logo_wordmark.xml"), vd(wv / 1.85, wh / 1.85, wv, wh, vd_word_paths(0, 0, pitch)))
    # PNG
    import cairosvg
    for name, svg, wpx in (("cubepi75_icon_1024.png", icon_svg(), 1024), ("cubepi75_icon_512.png", icon_svg(), 512),
                           ("cubepi75_icon_192.png", icon_svg(), 192), ("favicon_32.png", icon_svg(), 32)):
        cairosvg.svg2png(bytestring=svg.encode(), write_to=os.path.join(HERE, name), output_width=wpx, output_height=wpx)
    cairosvg.svg2png(bytestring=lk.encode(), write_to=os.path.join(HERE, "cubepi75_logo_1600.png"), output_width=1600)
    cairosvg.svg2png(bytestring=lockup_svg(bg="#0E1116")[0].encode(), write_to=os.path.join(HERE, "cubepi75_logo_dunkel_1600.png"), output_width=1600)
    cairosvg.svg2png(bytestring=lockup_svg(dark_text="#18202B", bg="#F4F6F9")[0].encode(), write_to=os.path.join(HERE, "cubepi75_logo_hell_1600.png"), output_width=1600)
    print("fertig", f(W), f(H), "Web-Logo", len(web), "Bytes")

if __name__ == "__main__":
    main()
