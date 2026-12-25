#include "gl_geo.h"

#include "skin.h"

namespace glcube {

void compute_blocks(const cube::CubeLayout &lay, Block out[6]) {
  cube::SkinGeo sk;
  for (int f = 0; f < 6; f++) {
    const int panel = f < 3 ? lay.upper[f] : lay.lower[f - 3];
    const int uc = lay.up_corner[panel];
    // Panelkoordinate -> kanonische Koordinate (u, v) der Flaeche (Umkehrung von canon_to_phys)
    int uv_of[cube::FACE][cube::FACE][2];
    for (int u = 0; u < cube::FACE; u++)
      for (int v = 0; v < cube::FACE; v++) {
        int x, y;
        cube::canon_to_phys(uc, u, v, x, y);
        uv_of[y][x][0] = u;
        uv_of[y][x][1] = v;
      }
    const cube::SkinGeo::Face &g = sk.g[f];
    auto pos = [&](int x, int y, float p[3]) {
      const int u = uv_of[y][x][0], v = uv_of[y][x][1];
      for (int i = 0; i < 3; i++) p[i] = g.p0[i] + u * g.ru[i] + v * g.rv[i];
    };
    float a[3], b[3], c[3];
    pos(0, 0, a);
    pos(1, 0, b);
    pos(0, 1, c);
    Block &o = out[panel];
    o.face = f;
    for (int i = 0; i < 3; i++) {
      o.O[i] = a[i];
      o.X[i] = b[i] - a[i];
      o.Y[i] = c[i] - a[i];
    }
  }
}

}  // namespace glcube
