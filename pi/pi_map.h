// Abbildung Bildspeicher (6 Bloecke zu 64x64 nebeneinander, 384x64) -> Leinwand der Matrix-Bibliothek. Ohne Hardware, am PC testbar.
//   Single:  ein Panel, Block "panel" liegt auf der 64x64-Leinwand.
//   Six3x2:  6 Panels als 3 parallele Ketten zu je 2 Panels (Adafruit Triple Bonnet). Leinwand 128x192, die Bibliothek stapelt parallele
//            Ketten untereinander: Block 0,1 = Kette 1 (Port 1), Block 2,3 = Kette 2, Block 4,5 = Kette 3. Innerhalb einer Kette ist der
//            niedrigere Block das Panel, das dem Pi am naechsten liegt.
//   Six2x3:  6 Panels als 2 parallele Ketten zu je 3 Panels (Leinwand 192x128): Block 0..2 = Kette 1, Block 3..5 = Kette 2.
//   Six1x6:  6 Panels in EINER Kette an einem Port (Leinwand 384x64): Block 0..5 = Reihenfolge in der Kette. Nur zum Aufbau/Ausrichten (ca. 3x
//            langsamer als 3 Ketten, die Auffrischrate liegt bei ca. 30 Hz).
#pragma once
#include <algorithm>
#include <cstdint>

#include "frame.h"

namespace pimap {

enum class Mode { Single, Six3x2, Six2x3, Six1x6 };

struct Place {
  int block, x0, y0;
};

struct Geometry {
  int chain, parallel;  // --led-chain, --led-parallel
  int w, h;             // Leinwand in Pixeln
  int per_row;          // Panels nebeneinander (= Kettenlaenge)
};

inline Geometry geometry(Mode m) {
  switch (m) {
    case Mode::Six3x2: return {2, 3, 2 * cube::FACE, 3 * cube::FACE, 2};
    case Mode::Six2x3: return {3, 2, 3 * cube::FACE, 2 * cube::FACE, 3};
    case Mode::Six1x6: return {6, 1, 6 * cube::FACE, cube::FACE, 6};
    default: return {1, 1, cube::FACE, cube::FACE, 1};
  }
}

inline int make_places(Mode m, int panel, Place out[6]) {
  if (m == Mode::Single) {
    out[0] = {panel, 0, 0};
    return 1;
  }
  const int per = geometry(m).per_row;
  // Gemessen am Aufbau (23.12.): Die Bibliothek zeigt den linken Teil der Leinwand auf dem Panel, das vom Pi am weitesten entfernt liegt.
  // Damit der niedrigere Block das Panel am Bonnet ist, wird die Reihenfolge innerhalb der Kette umgedreht.
  for (int i = 0; i < 6; i++) out[i] = {i, (per - 1 - i % per) * cube::FACE, (i / per) * cube::FACE};
  return 6;
}

// set(x, y, r, g, b) wird fuer jeden Pixel der gewaehlten Bloecke genau einmal aufgerufen
template <class Fn>
inline void blit(const cube::Frame &f, const Place *pl, int n, Fn set) {
  const uint8_t *d = f.data();
  for (int k = 0; k < n; k++) {
    for (int y = 0; y < cube::FACE; y++) {
      const uint8_t *row = d + ((size_t)y * cube::W + (size_t)pl[k].block * cube::FACE) * 3;
      for (int x = 0; x < cube::FACE; x++) set(pl[k].x0 + x, pl[k].y0 + y, row[x * 3], row[x * 3 + 1], row[x * 3 + 2]);
    }
  }
}

// Wie blit, aber nur die Leinwandspalten x_lo <= x < x_hi. Verschiedene Spaltenbereiche beruehren in der Matrix-Bibliothek nie dasselbe
// Speicherwort (ein Wort gehoert zu einer Zeile und einer Spalte, die parallelen Ketten und beiden Panelhaelften teilen sich nur die Bits).
// Damit koennen mehrere Threads gleichzeitig kopieren, jeder einen Bereich.
template <class Fn>
inline void blit_columns(const cube::Frame &f, const Place *pl, int n, int x_lo, int x_hi, Fn set) {
  const uint8_t *d = f.data();
  for (int k = 0; k < n; k++) {
    const int xa = std::max(x_lo, pl[k].x0) - pl[k].x0, xb = std::min(x_hi, pl[k].x0 + cube::FACE) - pl[k].x0;
    if (xa >= xb) continue;
    for (int y = 0; y < cube::FACE; y++) {
      const uint8_t *row = d + ((size_t)y * cube::W + (size_t)pl[k].block * cube::FACE) * 3;
      for (int x = xa; x < xb; x++) set(pl[k].x0 + x, pl[k].y0 + y, row[x * 3], row[x * 3 + 1], row[x * 3 + 2]);
    }
  }
}

// Teilt die Leinwandbreite in hoechstens "parts" Spaltenbereiche. Die Grenzen liegen auf Vielfachen von 16 Spalten (= eine Cache-Zeile mit 16
// Woertern der Matrix-Bibliothek), damit sich zwei Threads keine Cache-Zeile teilen. Rueckgabe: Zahl der Bereiche (>= 1).
inline int column_ranges(int canvas_w, int parts, int lo[], int hi[]) {
  if (parts < 1) parts = 1;
  int chunk = (canvas_w + parts - 1) / parts;
  chunk = (chunk + 15) / 16 * 16;
  int n = 0;
  for (int x = 0; x < canvas_w; x += chunk, n++) {
    lo[n] = x;
    hi[n] = std::min(canvas_w, x + chunk);
  }
  return n;
}

}  // namespace pimap
