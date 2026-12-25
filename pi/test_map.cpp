// PC-Test der Abbildung: jeder Pixel der gewaehlten Bloecke landet genau einmal an der richtigen Stelle der Leinwand.
#include <cstdio>
#include <vector>

#include "pi_map.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FEHLER Zeile %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

int main() {
  static cube::Frame f;
  uint8_t *d = f.raw();
  for (int y = 0; y < cube::H; y++)
    for (int x = 0; x < cube::W; x++) {  // Kennung je Pixel: r = Block, g = x im Block, b = y
      uint8_t *p = d + ((size_t)y * cube::W + x) * 3;
      p[0] = (uint8_t)(x / cube::FACE); p[1] = (uint8_t)(x % cube::FACE); p[2] = (uint8_t)y;
    }
  for (int mode = 0; mode < 9; mode++) {  // 0..5 ein Panel, 6 = 3 Ketten x 2, 7 = 2 Ketten x 3, 8 = 1 Kette x 6
    const pimap::Mode pm = mode == 6 ? pimap::Mode::Six3x2 : (mode == 7 ? pimap::Mode::Six2x3 : (mode == 8 ? pimap::Mode::Six1x6 : pimap::Mode::Single));
    const bool six = mode >= 6;
    const int panel = six ? 0 : mode;
    const pimap::Geometry geo = pimap::geometry(pm);
    pimap::Place pl[6];
    const int n = pimap::make_places(pm, panel, pl);
    const int cw = geo.w, ch = geo.h;
    CHECK(geo.chain * 64 == cw && geo.parallel * 64 == ch, "Modus %d: Leinwand passt nicht zu chain/parallel", mode);
    std::vector<int> hits((size_t)cw * ch, 0);
    bool ok = true;
    pimap::blit(f, pl, n, [&](int x, int y, uint8_t r, uint8_t g, uint8_t b) {
      if (x < 0 || y < 0 || x >= cw || y >= ch) { ok = false; return; }
      hits[(size_t)y * cw + x]++;
      const int blk = six ? (y / 64) * geo.per_row + (geo.per_row - 1 - x / 64) : panel;
      if (r != blk || g != x % 64 || b != y % 64) ok = false;
    });
    long total = 0, zero = 0;
    for (int h : hits) { total += h; zero += h == 0; CHECK(h <= 1, "Pixel doppelt belegt"); }
    CHECK(ok, "Modus %d: Pixel am falschen Platz oder ausserhalb", mode);
    CHECK(zero == 0, "Modus %d: %ld Pixel der Leinwand nicht belegt", mode, zero);
    CHECK(total == (long)cw * ch, "Modus %d: %ld statt %d Pixel", mode, total, cw * ch);
  }
  // Spaltenaufteilung: jede Aufteilung muss genau dieselben Pixel liefern wie blit, ohne Ueberschneidung der Bereiche
  for (int mode = 0; mode < 4; mode++) {
    const pimap::Mode pm = mode == 1 ? pimap::Mode::Six3x2 : (mode == 2 ? pimap::Mode::Six2x3 : (mode == 3 ? pimap::Mode::Six1x6 : pimap::Mode::Single));
    const pimap::Geometry geo = pimap::geometry(pm);
    pimap::Place pl[6];
    const int n = pimap::make_places(pm, 2, pl);
    for (int parts = 1; parts <= 4; parts++) {
      int lo[8], hi[8];
      const int cnt = pimap::column_ranges(geo.w, parts, lo, hi);
      CHECK(cnt >= 1 && cnt <= parts && lo[0] == 0 && hi[cnt - 1] == geo.w, "Spaltenbereiche decken die Leinwand nicht ab (Modus %d, %d Teile)", mode, parts);
      for (int i = 1; i < cnt; i++) CHECK(lo[i] == hi[i - 1] && lo[i] % 16 == 0, "Spaltenbereiche schliessen nicht an / nicht auf 16 ausgerichtet");
      std::vector<int> hits((size_t)geo.w * geo.h, 0);
      bool ok = true;
      for (int i = 0; i < cnt; i++)
        pimap::blit_columns(f, pl, n, lo[i], hi[i], [&](int x, int y, uint8_t r, uint8_t, uint8_t) {
          if (x < lo[i] || x >= hi[i]) ok = false;
          else hits[(size_t)y * geo.w + x]++;
          (void)r;
        });
      long bad = 0;
      for (int h : hits) bad += h != 1;
      CHECK(ok, "blit_columns schreibt ausserhalb seines Bereichs (Modus %d, %d Teile)", mode, parts);
      CHECK(bad == 0, "blit_columns: %ld Pixel nicht genau einmal (Modus %d, %d Teile)", bad, mode, parts);
    }
  }
  if (fails) { printf("%d Fehler\n", fails); return 1; }
  printf("Abbildung: alle Modi (6 einzelne Panels, 3 Ketten x 2 und 2 Ketten x 3) in Ordnung\n");
  return 0;
}
