// Spielachsen einer Flaeche: die Achsen des 64 x 64 Panels, so gedreht gewaehlt, dass x nach rechts unten und y nach links unten zeigt
// (Spiel um 45 Grad gedreht, dafuer fuellt ein Rechteck das ganze Panel statt nur die Raute). Liefert die Einheitsvektoren gx, gy in
// Flaechenkoordinaten (X rechts, Y unten, Mitte der Flaeche = 0); Spielkoordinaten: xg = X*gx[0] + Y*gx[1], yg = X*gy[0] + Y*gy[1].
#pragma once
#include <cmath>

#include "clockviz.h"

namespace cube {

inline void game_axes(const TextFrame &ff, int fc, float gx[2], float gy[2]) {
  const float c[4][2] = {{ff.ax[fc], ff.ay[fc]}, {-ff.ax[fc], -ff.ay[fc]}, {ff.bx[fc], ff.by[fc]}, {-ff.bx[fc], -ff.by[fc]}};
  int best = 0;
  float bs = -1e9f;
  for (int i = 0; i < 4; i++) {
    const float n = std::sqrt(c[i][0] * c[i][0] + c[i][1] * c[i][1]);
    const float sc = std::fmin(c[i][0], c[i][1]) / (n > 0 ? n : 1.0f);   // beide Komponenten positiv und gleich gross: 45 Grad nach rechts unten
    if (sc > bs) { bs = sc; best = i; }
  }
  const float n = std::sqrt(c[best][0] * c[best][0] + c[best][1] * c[best][1]);
  gx[0] = c[best][0] / n; gx[1] = c[best][1] / n;
  gy[0] = -gx[1]; gy[1] = gx[0];
}

}  // namespace cube
