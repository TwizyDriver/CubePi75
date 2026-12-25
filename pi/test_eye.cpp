// Test: Eyecatcher Plasmakugel, Schwarzes Loch, Auge.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

#include "anim.h"
#include "eyecatch.h"
#include "pi_layout.h"
#include "registry.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static double ms_render(SkinShow &a, int n) {
  Frame f;
  Inputs in;
  double t = 0;
  for (int i = 0; i < n; i++) {
    a.set_inputs(in);
    a.update(16);
    const auto t0 = std::chrono::steady_clock::now();
    a.render(f);
    t += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }
  return t / n;
}

static bool finite_frame(const Frame &f) {
  (void)f;
  return true;  // uint8: immer gueltig; NaN landet ueber to8 bei 0
}

int main() {
  // --- Registry
  for (const char *n : {"plasmakugel", "schwarzesloch", "auge", "aurora"}) {
    auto a = make_by_name(n, pi_layout::blocks);
    CHECK(a != nullptr);
    CHECK(dynamic_cast<SkinShow *>(a.get()) != nullptr);
  }

  // --- Plasmakugel
  {
    PlasmaBall p(pi_layout::blocks, 3);
    Frame f;
    Inputs in;
    int max_bolts = 0, min_lit = 1 << 30, max_lit = 0;
    for (int i = 0; i < 250; i++) {
      p.set_inputs(in); p.update(16); p.render(f);
      max_bolts = std::max(max_bolts, p.fil_count());
      if (i > 60) { min_lit = std::min(min_lit, p.lit()); max_lit = std::max(max_lit, p.lit()); }
    }
    printf("Plasma: Faeden %d, lit %d..%d, Nachleuchten %d\n", max_bolts, min_lit, max_lit, p.glow_cells());
    CHECK(max_bolts >= 7);
    CHECK(min_lit > 100);
    CHECK(max_lit < SkinGeo::CELLS / 2);
    // Schuetteln erzeugt mehr Blitze
    PlasmaBall a(pi_layout::blocks, 3), b(pi_layout::blocks, 3);
    long sa = 0, sb = 0;
    for (int i = 0; i < 400; i++) {
      Inputs i0, i1;
      i1.shake = 1.0f;
      a.set_inputs(i0); a.update(16); a.render(f); sa += a.bolt_count() + a.fil_count();
      b.set_inputs(i1); b.update(16); b.render(f); sb += b.bolt_count() + b.fil_count();
    }
    printf("Plasma: Blitze je Bild ruhig %.2f, geschuettelt %.2f\n", sa / 400.0, sb / 400.0);
    CHECK(sb > sa * 1.5);
    // Wurzel leuchtet
    PlasmaBall c(pi_layout::blocks, 3);
    c.set_inputs(in); c.update(16); c.render(f);
    const float *u = c.fil_[0].dir;  // Wurzel: dort kommt der Stamm an
    SkinGeo sk; int face; float pp[3];
    CHECK(project_dir(u, face, pp));
    const int cell = sk.cell_of(pp, face);
    CHECK(c.rgb_[3 * cell] + c.rgb_[3 * cell + 1] + c.rgb_[3 * cell + 2] > 300);
    CHECK(finite_frame(f));
    printf("Plasma: %.3f ms je Bild\n", ms_render(c, 200));
  }

  // --- Schwarzes Loch
  {
    BlackHole h(pi_layout::blocks, 3);
    Frame f;
    Inputs in;
    h.set_inputs(in); h.update(16); h.render(f);
    SkinGeo sk;
    int face; float pp[3];
    CHECK(project_dir(h.center_, face, pp));
    const int cc = sk.cell_of(pp, face);
    const int s = h.rgb_[3 * cc] + h.rgb_[3 * cc + 1] + h.rgb_[3 * cc + 2];
    printf("BH: Mittelzelle Summe %d, lit %d\n", s, h.lit());
    CHECK(s < 30);                                      // Schatten ist schwarz
    CHECK(h.lit() > SkinGeo::CELLS / 2);                // Hintergrund (schwach blau) fuellt die Haut
    // Scheibe: irgendwo in der Naehe deutlich hell
    int bright = 0;
    for (int c = 0; c < SkinGeo::CELLS; c++) bright += (h.rgb_[3 * c] > 150);
    printf("BH: helle Zellen %d\n", bright);
    CHECK(bright > 30 && bright < 1500);
    // Das Loch wandert
    const float c0[3] = {h.center_[0], h.center_[1], h.center_[2]};
    for (int i = 0; i < 625; i++) { h.set_inputs(in); h.update(16); }
    const float dd = c0[0] * h.center_[0] + c0[1] * h.center_[1] + c0[2] * h.center_[2];
    printf("BH: Winkel nach 10 s: %.2f rad\n", std::acos(std::min(1.0f, dd)));
    CHECK(dd < 0.9f);
    // Schuetteln macht heller
    BlackHole x(pi_layout::blocks, 3), y(pi_layout::blocks, 3);
    Inputs i1; i1.shake = 1.0f;
    x.set_inputs(in); x.update(16); x.render(f);
    y.set_inputs(i1); y.update(16); y.render(f);
    long sx = 0, sy = 0;
    for (size_t k = 0; k < x.rgb_.size(); k++) { sx += x.rgb_[k]; sy += y.rgb_[k]; }
    CHECK(sy > sx);
    printf("BH: %.3f ms je Bild\n", ms_render(h, 100));
  }

  // --- Auge
  {
    Eye e(pi_layout::blocks, 2);
    Frame f;
    Inputs in;
    int closed_frames = 0, lit_max = 0, lit_min = 1 << 30;
    float gx_min = 9, gx_max = -9;
    for (int i = 0; i < 1250; i++) {  // 20 s
      e.set_inputs(in); e.update(16); e.render(f);
      if (e.lid_ < 0.3f) closed_frames++;
      lit_max = std::max(lit_max, e.lit()); lit_min = std::min(lit_min, e.lit());
      gx_min = std::min(gx_min, e.gaze_[0]); gx_max = std::max(gx_max, e.gaze_[0]);
    }
    printf("Auge: geschlossen in %d Bildern, lit %d..%d, Blick x %.2f..%.2f\n", closed_frames, lit_min, lit_max, gx_min, gx_max);
    CHECK(closed_frames > 3);          // blinzelt
    CHECK(lit_min < lit_max);          // Bild aendert sich beim Blinzeln
    CHECK(gx_max - gx_min > 0.15f);    // Blick wandert
    CHECK(gx_min >= -0.43f && gx_max <= 0.43f);
    // Pupille weitet sich beim Schuetteln
    Eye p1(pi_layout::blocks, 2), p2(pi_layout::blocks, 2);
    Inputs sh; sh.shake = 1.0f;
    for (int i = 0; i < 125; i++) { p1.set_inputs(in); p1.update(16); p2.set_inputs(sh); p2.update(16); }
    printf("Auge: Pupille ruhig %.3f, geschuettelt %.3f\n", p1.pupil_, p2.pupil_);
    CHECK(p2.pupil_ > p1.pupil_ + 0.05f);
    // Blick folgt dem Kippen: neigen, dann kurz danach ist der Blick verschoben
    Eye t1(pi_layout::blocks, 2);
    Inputs tl;
    for (int i = 0; i < 300; i++) { t1.set_inputs(in); t1.update(16); }  // Ruhelage lernen
    float dx = 0;
    tl.down[0] = -0.9f; tl.down[1] = -0.3f; tl.down[2] = -0.3f;
    for (int k = 0; k < 3; k++) tl.down[k] *= 1.0f / std::sqrt(0.81f + 0.09f + 0.09f);
    float dev = 0;
    for (int i = 0; i < 40; i++) { t1.set_inputs(tl); t1.update(16); dev = std::max(dev, std::fabs(t1.gaze_[0]) + std::fabs(t1.gaze_[1])); }
    (void)dx;
    printf("Auge: Blickabweichung nach Kippen %.2f\n", dev);
    CHECK(dev > 0.05f);
    // Reshuffle aendert die Irisfarbe
    e.reshuffle(1);
    CHECK(e.iris_ == 1);
    printf("Auge: %.3f ms je Bild\n", ms_render(e, 100));
  }

  // --- Polarlicht
  {
    Aurora a(pi_layout::blocks, 3);
    Frame f;
    Inputs in;
    a.set_inputs(in); a.update(16); a.render(f);
    long g = 0, r = 0, up_g = 0, low_g = 0;
    SkinGeo sk;
    for (int c = 0; c < SkinGeo::CELLS; c++) {
      float p[3]; sk.cell_pos(c, p);
      const float l = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
      const float h = (p[0] + p[1] + p[2]) / (l * 1.7320508f);
      g += a.rgb_[3 * c + 1]; r += a.rgb_[3 * c];
      if (h < -0.4f) low_g += a.rgb_[3 * c + 1]; else if (h > 0.0f && h < 0.6f) up_g += a.rgb_[3 * c + 1];
    }
    printf("Aurora: Gruen %ld Rot %ld, Band %ld, unten %ld, lit %d\n", g, r, up_g, low_g, a.lit());
    CHECK(g > 2 * r);                 // vorwiegend gruen
    CHECK(up_g > low_g);              // Vorhang liegt ueber dem Horizont
    // Sonnensturm: heller und roetlicher
    Aurora q(pi_layout::blocks, 3);
    Inputs sh; sh.shake = 1.0f;
    for (int i = 0; i < 250; i++) { q.set_inputs(sh); q.update(16); }
    q.render(f);
    long g2 = 0, r2 = 0;
    for (int c = 0; c < SkinGeo::CELLS; c++) { g2 += q.rgb_[3 * c + 1]; r2 += q.rgb_[3 * c]; }
    printf("Aurora Sturm: Gruen %ld Rot %ld storm %.2f\n", g2, r2, q.storm_);
    CHECK(g2 > g && r2 > r);
    // Sturm klingt wieder ab
    for (int i = 0; i < 1500; i++) { q.set_inputs(in); q.update(16); }
    CHECK(q.storm_ < 0.1f);
    printf("Aurora: %.3f ms je Bild\n", ms_render(a, 100));
  }
  // Aurora reagiert auf Musik: lauter Bass + Schlaege = heller und Sturm; ohne Ton unveraendert
  {
    Aurora q(pi_layout::blocks, 3), m(pi_layout::blocks, 3);
    Inputs quiet, mus;
    Frame fq, fm;
    long sq = 0, sm = 0;
    uint32_t beat = 0;
    for (int i = 0; i < 500; i++) {
      if (i % 30 == 0) beat++;  // knapp zwei Schlaege je Sekunde
      mus.level = 0.7f; mus.beat_id = beat;
      for (int b = 0; b < 16; b++) mus.bands[b] = b < 4 ? 0.9f : 0.3f;
      q.set_inputs(quiet); q.update(16); q.render(fq);
      m.set_inputs(mus); m.update(16); m.render(fm);
    }
    for (size_t i = 0; i < (size_t)W * H * 3; i++) { sq += fq.data()[i]; sm += fm.data()[i]; }
    printf("Aurora mit Musik: Helligkeit %ld gegen %ld ohne, storm %.2f\n", sm, sq, m.storm_);
    CHECK(sm > sq * 1.15);
    CHECK(m.storm_ > 0.5f && q.storm_ < 0.01f);
  }

  // --- Determinismus
  {
    for (const char *n : {"plasmakugel", "schwarzesloch", "auge", "aurora"}) {
      auto a = make_by_name(n, pi_layout::blocks), b = make_by_name(n, pi_layout::blocks);
      Frame fa, fb;
      Inputs in;
      for (int i = 0; i < 200; i++) { a->set_inputs(in); a->update(16); a->render(fa); b->set_inputs(in); b->update(16); b->render(fb); }
      CHECK(std::memcmp(fa.data(), fb.data(), (size_t)W * H * 3) == 0);
    }
  }

  printf(g_fail ? "%d FEHLER\n" : "test_eye: alles ok\n", g_fail);
  return g_fail ? 1 : 0;
}
