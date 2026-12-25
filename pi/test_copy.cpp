// PC-Test der Kopier-Threads: gleiches Ergebnis wie ein einzelner Durchlauf, viele Wiederholungen (mit -fsanitize=thread auf Datenrennen pruefen).
#include <cstdio>
#include <cstring>
#include <vector>

#include "copy_pool.h"

int main() {
  static cube::Frame f;
  int bad = 0;
  for (int mode = 0; mode < 4; mode++) {
    const pimap::Mode pm = mode == 1 ? pimap::Mode::Six3x2 : (mode == 2 ? pimap::Mode::Six2x3 : (mode == 3 ? pimap::Mode::Six1x6 : pimap::Mode::Single));
    const pimap::Geometry geo = pimap::geometry(pm);
    pimap::Place pl[6];
    const int n = pimap::make_places(pm, 1, pl);
    for (int parts = 1; parts <= 4; parts++) {
      CopyPool pool(geo.w, parts, false);
      std::vector<uint8_t> ref((size_t)geo.w * geo.h * 3), out(ref.size());
      for (int iter = 0; iter < 300; iter++) {
        uint8_t *d = f.raw();
        for (size_t i = 0; i < (size_t)cube::W * cube::H * 3; i++) d[i] = (uint8_t)(i * 2654435761u >> 13) + iter;
        pimap::blit(f, pl, n, [&](int x, int y, uint8_t r, uint8_t g, uint8_t b) {
          uint8_t *p = &ref[((size_t)y * geo.w + x) * 3];
          p[0] = r; p[1] = g; p[2] = b;
        });
        std::fill(out.begin(), out.end(), 0);
        pool.run([&](int lo, int hi) {
          pimap::blit_columns(f, pl, n, lo, hi, [&](int x, int y, uint8_t r, uint8_t g, uint8_t b) {
            uint8_t *p = &out[((size_t)y * geo.w + x) * 3];
            p[0] = r; p[1] = g; p[2] = b;
          });
        });
        if (ref != out) bad++;
      }
    }
  }
  if (bad) { printf("%d abweichende Durchlaeufe\n", bad); return 1; }
  printf("Kopier-Threads: identisches Ergebnis in allen Modi, 1..4 Teile\n");
  return 0;
}
