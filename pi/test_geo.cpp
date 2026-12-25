// PC-Test: die affine Beschreibung (O, X, Y je Block) trifft fuer jedes der 24576 Pixel die Raumposition, die SkinGeo und PanelMap vorgeben.
#include <cmath>
#include <cstdio>

#include "gl_geo.h"
#include "pi_layout.h"
#include "skin.h"

int main() {
  const cube::CubeLayout &lay = pi_layout::blocks;
  glcube::Block bl[6];
  glcube::compute_blocks(lay, bl);
  cube::SkinGeo sk;
  cube::PanelMap pm[6];
  cube::make_panel_maps(lay, pm);
  double maxerr = 0;
  int bad = 0, n = 0;
  bool seen[6] = {};
  for (int f = 0; f < 6; f++) {
    for (int u = 0; u < cube::FACE; u++)
      for (int v = 0; v < cube::FACE; v++) {
        const int byte = pm[f].base + u * pm[f].du + v * pm[f].dv;
        const int idx = byte / 3, x = idx % cube::W, y = idx / cube::W;
        const int blk = x / cube::FACE, px = x % cube::FACE;
        seen[blk] = true;
        for (int i = 0; i < 3; i++) {
          const double want = sk.g[f].p0[i] + u * sk.g[f].ru[i] + v * sk.g[f].rv[i];
          const double got = bl[blk].O[i] + px * bl[blk].X[i] + y * bl[blk].Y[i];
          maxerr = std::fmax(maxerr, std::fabs(want - got));
        }
        n++;
        if (bl[blk].face != f) bad++;
      }
  }
  bool all = true;
  for (int b = 0; b < 6; b++) all = all && seen[b];
  printf("%d Pixel geprueft, groesste Abweichung %.2e, falsche Flaeche %d, alle 6 Bloecke belegt: %s\n", n, maxerr, bad, all ? "ja" : "NEIN");
  if (maxerr > 1e-4 || bad || !all) { printf("FEHLER\n"); return 1; }
  printf("Geometrie in Ordnung\n");
  return 0;
}
