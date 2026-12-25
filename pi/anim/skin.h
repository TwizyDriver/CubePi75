// Haut des Wuerfels als gemeinsame Grundlage fuer Laeufer (Blitze, Murmeln, Schlange, Schwarm): Flaechenrahmen, Zellen,
// Uebergang ueber Kanten, Spurfelder. Reines C++17, ohne Hardware.
//
// Ein Laeufer hat Position p (3D, liegt auf der Haut: Betrag der Normalenkomponente = 1) und eine Richtung h (3D, in der Flaechenebene).
// Zellindex = face<<12 | v<<6 | u (kanonische Koordinaten, wie bei Physarum). Flaechen 0..2 haben Normale +x,+y,+z, 3..5 -x,-y,-z.
#pragma once
#include <cstdint>

#include "anim.h"
#include "effects.h"

namespace cube {

class SkinGeo {
 public:
  SkinGeo();
  static constexpr int CELLS = 6 * FACE * FACE;
  static constexpr float kPitch = 2.0f / 64.0f;  // Pixelabstand im Raum

  struct Face { float p0[3], ru[3], rv[3]; };  // Mitte von Pixel (0,0), Schritt in u, Schritt in v
  Face g[6];
  uint16_t edge[6][4][FACE];  // Zelle hinter der Kante: 0 = u=63, 1 = v=63, 2 = u=0, 3 = v=0; Index = Position entlang der Kante

  static int axis(int face) { return face % 3; }
  static float sign(int face) { return face < 3 ? 1.0f : -1.0f; }

  // Laeufer ueber Kanten bewegen: p/h werden angepasst, face wechselt. h behaelt seinen Betrag.
  void settle(float p[3], float h[3], int &face) const;
  int cell_of(const float p[3], int face) const;  // naechste Zelle (an den Rand geklemmt)
  void cell_pos(int cell, float out[3]) const;    // Raumposition der Zellmitte
  // die vier Nachbarzellen (ueber Kanten hinweg)
  void neighbors4(int cell, int out[4]) const;
  // Zufallspunkt auf der Haut (face und 3D-Position); margin/span in Pixeln
  void place(int face, float u, float v, float p[3]) const;

  // Hilfen fuer Richtungen
  static void tangent(const float v[3], int face, float out[3]);  // Normalenanteil entfernen
  static void rotate(const float h[3], int face, float c, float s, float out[3]);  // um die Flaechennormale drehen (Winkel: cos c, sin s)
  static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
  static void normalize(float v[3]);  // Einheitsvektor; bei Nulllaenge unveraendert
};

// Zwei Bildebenen ueber die ganze Haut: Helligkeit und Farbton (je 24 KB), im gemeinsamen Arbeitsspeicher
struct TrailField {
  uint8_t *inten = nullptr, *hue = nullptr;
  void decay(float factor);  // alle Helligkeiten * factor (0..1)
  void clear();
  void deposit(int cell, int value, uint8_t h);  // Maximum bilden, Farbton der staerkeren Quelle
};

// Farbverlauf aus Stuetzstellen (idx 0..255, linear gemischt). cyclic: der letzte Wert geht in den ersten ueber.
struct ColorStop { int idx; uint8_t r, g, b; };
void build_palette(uint8_t pal[256][3], const ColorStop *stops, int n, bool cyclic);

// Aufwaertskompatible Bilineare 2x-Hochrechnung 32 -> 64: Pixel u liegt bei Zellkoordinate u/2 - 0.25
struct Up2x {
  uint8_t i0[FACE], i1[FACE], w1[FACE];  // w1 = Gewicht von i1 in Viertel
  Up2x();
};
const Up2x &up2x();

// 256 Farbtoene (volle Saettigung, Helligkeit 255), als Farbtabelle
struct HuePalette {
  uint8_t c[256][3];
  HuePalette();
};

}  // namespace cube

#include <cstdlib>
// Schleifenrahmen: ruft den Rumpf fuer jedes Pixel einer Flaeche; u, v = kanonische Koordinaten, p = Zeiger auf das Pixel im Bildspeicher `out`.
// Die innere Schleife laeuft entlang der Bildzeile (kleinerer Byte-Abstand).
#define SKIN_FACE_LOOP(MAP, ...)                                                     \
  do {                                                                               \
    if (std::abs((MAP).du) <= std::abs((MAP).dv)) {                                  \
      for (int v = 0; v < FACE; v++) {                                               \
        uint8_t *p = out + (MAP).base + v * (MAP).dv;                                \
        for (int u = 0; u < FACE; u++, p += (MAP).du) { __VA_ARGS__ }                \
      }                                                                              \
    } else {                                                                         \
      for (int u = 0; u < FACE; u++) {                                               \
        uint8_t *p = out + (MAP).base + u * (MAP).du;                                \
        for (int v = 0; v < FACE; v++, p += (MAP).dv) { __VA_ARGS__ }                \
      }                                                                              \
    }                                                                                \
  } while (0)
