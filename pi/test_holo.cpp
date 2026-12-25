// Test: drei Hologramm-Animationen (Erde, Formen, Gitterboden).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

#include "anim.h"
#include "holo.h"
#include "pi_layout.h"
#include "registry.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static void dir_of(float lat_deg, float lon_deg, float d[3]) {
  const float la = lat_deg * 3.14159265f / 180.0f, lo = lon_deg * 3.14159265f / 180.0f;
  d[0] = std::cos(la) * std::cos(lo); d[1] = std::cos(la) * std::sin(lo); d[2] = std::sin(la);
}

struct Stat { int lit_min = 1 << 30, lit_max = 0, glitch_frames = 0; float flick_min = 9; double ms = 0; int frames = 0; };

static Stat run(HoloBase &a, float seconds, bool tilt) {
  Stat s;
  Frame f;
  Inputs in;
  uint32_t r = 5;
  const int n = (int)(seconds * 62.5f);
  for (int i = 0; i < n; i++) {
    if (tilt && i % 250 == 0) {
      r = r * 1664525u + 1013904223u;
      float v[3] = {((r >> 4) & 255) / 127.5f - 1.0f, ((r >> 12) & 255) / 127.5f - 1.0f, ((r >> 20) & 255) / 127.5f - 1.0f};
      const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) + 1e-3f;
      for (int k = 0; k < 3; k++) in.down[k] = v[k] / l;
    }
    a.set_inputs(in);
    a.update(16);
    const auto t0 = std::chrono::steady_clock::now();
    a.render(f);
    s.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    s.frames++;
    if (i > 100) {  // nach dem Einblenden
      const int l = a.lit();
      s.lit_min = std::min(s.lit_min, l);
      s.lit_max = std::max(s.lit_max, l);
    }
    s.glitch_frames += a.glitching();
    s.flick_min = std::min(s.flick_min, a.flicker());
  }
  return s;
}

int main() {
  // ---- Erde: Karte stimmt (bekannte Orte), Kuestenlinie vorhanden
  {
    HoloEarth e(pi_layout::blocks, 1);
    struct P { float lat, lon; bool land; const char *n; };
    const P pts[] = {{52, 13, true, "Berlin"}, {51, 6, true, "Niederrhein"}, {0, -30, false, "Atlantik"}, {-25, 135, true, "Australien"},
                     {15, 20, true, "Sahara"}, {0, -150, false, "Pazifik"}, {40, -100, true, "USA"}, {-75, 0, true, "Antarktis"},
                     {-40, 80, false, "Indischer Ozean"}, {60, 100, true, "Sibirien"}};
    for (const P &p : pts) {
      float d[3];
      dir_of(p.lat, p.lon, d);
      CHECK(e.land_at(p.lat, p.lon) == p.land);
      if (e.land_dir(d) != p.land) printf("  Wuerfelkarte falsch bei %s\n", p.n);
      CHECK(e.land_dir(d) == p.land);
    }
    printf("Erde: Landanteil %.2f, Kuestenzellen %d\n", e.land_fraction(), e.edge_cells());
    CHECK(e.land_fraction() > 0.25f && e.land_fraction() < 0.40f);
    CHECK(e.edge_cells() > 800 && e.edge_cells() < 6000);
    Stat s = run(e, 20.0f, true);
    printf("Hologramm Erde: %d..%d Zellen leuchten, %.2f ms je Bild, Flackern min %.2f, Stoerungsbilder %d\n", s.lit_min, s.lit_max, s.ms / s.frames, s.flick_min, s.glitch_frames);
    CHECK(s.lit_min > 2500 && s.lit_max < 14000);
    CHECK(s.glitch_frames > 0 && s.flick_min < 0.9f && s.flick_min > 0.3f);
    CHECK(e.spin_ > 5.0f);
  }
  // ---- Formen: wechseln alle 10 s, immer sichtbar
  {
    HoloShapes h(pi_layout::blocks, 2);
    CHECK(h.shape() == 0);
    for (int k = 0; k < 3; k++) CHECK(!h.segs_[k].empty() && !h.dots_[k].empty());
    CHECK(h.segs_[1].size() == 60);  // Ikosaeder: 30 Kanten innen und aussen
    Stat s = run(h, 9.0f, false);
    CHECK(h.shape() == 0);
    run(h, 2.0f, false);
    CHECK(h.shape() == 1);
    run(h, 10.0f, false);
    CHECK(h.shape() == 2);
    run(h, 10.0f, false);
    CHECK(h.shape() == 0);
    printf("Holoformen: %d..%d Zellen, %.2f ms je Bild\n", s.lit_min, s.lit_max, s.ms / s.frames);
    CHECK(s.lit_min > 120 && s.lit_max < 3500);
    CHECK(std::string(h.status()) == "Pyramide");
  }
  // ---- Gitterboden: Boden unten hell, Horizont leuchtet, oben nur Stroeme
  {
    HoloGrid g(pi_layout::blocks, 4);
    Inputs in;
    Frame f;
    for (int i = 0; i < 200; i++) { g.set_inputs(in); g.update(16); }
    g.render(f);
    const float *dirs = holo_dirs().d.data();
    long below = 0, above = 0, hor = 0, hor_lit = 0, nb = 0, na = 0;
    const float up[3] = {-in.down[0], -in.down[1], -in.down[2]};
    for (int c = 0; c < SkinGeo::CELLS; c++) {
      const float h = dirs[3 * c] * up[0] + dirs[3 * c + 1] * up[1] + dirs[3 * c + 2] * up[2];
      const int v = g.inten_[c];
      if (h < -0.1f) { below += v > 0; nb++; }
      if (h > 0.1f) { above += v > 0; na++; }
      if (std::fabs(h) < 0.015f) { hor++; hor_lit += v > 60; }
    }
    printf("Gitterboden: unten %.2f, oben %.2f der Zellen hell, Horizont %.2f\n", (double)below / nb, (double)above / na, (double)hor_lit / std::max(1L, hor));
    CHECK((double)below / nb > 0.08 && (double)above / na < (double)below / nb);
    CHECK((double)hor_lit / std::max(1L, hor) > 0.8);
    Stat s = run(g, 15.0f, true);
    printf("Gitterboden: %d..%d Zellen, %.2f ms je Bild\n", s.lit_min, s.lit_max, s.ms / s.frames);
    CHECK(s.lit_min > 800);
  }
  // ---- Schwerkraft dreht das Hologramm: anderes Bild bei anderer Lage; gleiche Eingabe gibt gleiches Bild (deterministisch)
  {
    HoloEarth a(pi_layout::blocks, 9), b(pi_layout::blocks, 9);
    Inputs i1, i2;
    i2.down[0] = 1; i2.down[1] = 0; i2.down[2] = 0;
    Frame fa, fb, fc;
    HoloEarth c(pi_layout::blocks, 9);
    for (int i = 0; i < 100; i++) { a.set_inputs(i1); a.update(16); b.set_inputs(i1); b.update(16); c.set_inputs(i2); c.update(16); }
    a.render(fa); b.render(fb); c.render(fc);
    CHECK(std::memcmp(fa.data(), fb.data(), W * H * 3) == 0);
    CHECK(std::memcmp(fa.data(), fc.data(), W * H * 3) != 0);
  }
  // ---- Registry
  for (const char *n : {"hologramm", "holoformen", "holoraster"}) CHECK(make_by_name(n, pi_layout::blocks) != nullptr);

  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Hologramme in Ordnung\n");
  return 0;
}
