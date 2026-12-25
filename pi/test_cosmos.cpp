// Test: Weltraum-Animationen Supernova, Planet, Sternschnuppen.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "anim.h"
#include "cosmos.h"
#include "pi_layout.h"
#include "registry.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static long total(const SkinShow &a) {
  long s = 0;
  for (uint8_t v : a.rgb_) s += v;
  return s;
}
static double ms_render(SkinShow &a, int n) {
  Frame f; Inputs in; double t = 0;
  for (int i = 0; i < n; i++) {
    a.set_inputs(in); a.update(16);
    const auto t0 = std::chrono::steady_clock::now();
    a.render(f);
    t += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }
  return t / n;
}

int main() {
  for (const char *n : {"supernova", "planet", "sternschnuppen"}) {
    auto a = make_by_name(n, pi_layout::blocks);
    CHECK(a != nullptr);
    CHECK(dynamic_cast<SkinShow *>(a.get()) != nullptr);
  }
  Frame f;
  Inputs in;

  // --- Supernova
  {
    Supernova s(pi_layout::blocks, 3);
    long before = 0, flash_peak = 0, late = 0;
    float r_prev = 0;
    bool grows = true;
    int cycles0 = s.cycles_;
    for (int i = 0; i < (int)(40 * 62.5f); i++) {
      s.set_inputs(in); s.update(16); s.render(f);
      const float c = s.cyc_;
      if (c > 6.0f && c < 6.9f) before = std::max(before, total(s));
      if (c > 7.4f && c < 7.6f) flash_peak = std::max(flash_peak, total(s));
      if (c > 20.0f && c < 21.0f) late = total(s);
      if (c > 8.0f && c < 17.0f) { const float r = s.shock_radius(); if (r < r_prev) grows = false; r_prev = r; }
    }
    printf("Supernova: vor %ld, Blitz %ld, spaeter %ld, Zyklen %d\n", before, flash_peak, late, s.cycles_ - cycles0);
    CHECK(flash_peak > before * 3);        // weisser Blitz
    CHECK(late > before);                  // Nebel fuellt die Haut
    CHECK(grows);
    CHECK(s.cycles_ - cycles0 >= 1);       // Zyklus startet neu
    // Schuetteln zuendet vorzeitig
    Supernova q(pi_layout::blocks, 3);
    Inputs sh; sh.shake = 1.0f;
    for (int i = 0; i < 250; i++) { q.set_inputs(in); q.update(16); }   // 4 s ruhig
    for (int i = 0; i < 30; i++) { q.set_inputs(sh); q.update(16); }
    CHECK(q.cyc_ >= Supernova::kStar);
    printf("Supernova: %.3f ms je Bild\n", ms_render(s, 100));
  }

  // --- Planet
  {
    Planet p(pi_layout::blocks, 3);
    p.set_inputs(in); p.update(16); p.render(f);
    SkinGeo sk;
    int disc = 0, outside_bright = 0;
    const float *B = p.center_;
    for (int c = 0; c < SkinGeo::CELLS; c++) {
      float pos[3]; sk.cell_pos(c, pos);
      const float l = std::sqrt(pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2]);
      const float cb = (pos[0] * B[0] + pos[1] * B[1] + pos[2] * B[2]) / l;
      const float rho = std::acos(std::min(1.0f, cb));
      const int s = p.rgb_[3 * c] + p.rgb_[3 * c + 1] + p.rgb_[3 * c + 2];
      if (rho < Planet::kRadius * 0.9f && s > 60) disc++;
      if (rho > Planet::kRadius * 1.15f && rho < 1.6f && s > 150) outside_bright++;
    }
    printf("Planet: Scheibe %d, helle Zellen ausserhalb (Ringe/Mond) %d, Variante %d\n", disc, outside_bright, p.variant_);
    CHECK(disc > 600);
    CHECK(outside_bright > 40);   // Ringe
    // Wechsel der Planetenart nach einer Runde
    const int v0 = p.variant_;
    for (int i = 0; i < (int)(95 * 62.5f); i++) { p.set_inputs(in); p.update(16); }
    CHECK(p.variant_ != v0);
    for (int i = 0; i < 200; i++) { p.set_inputs(in); p.update(16); }
    p.render(f);
    CHECK(p.lit() > 1500);  // Hintergrund ist schwarz: nur Planet, Ringe, Mond und Sterne leuchten
    printf("Planet: %.3f ms je Bild\n", ms_render(p, 100));
  }

  // --- Sternschnuppen
  {
    Meteors a(pi_layout::blocks, 3), b(pi_layout::blocks, 3);
    Inputs sh; sh.shake = 1.0f;
    int max_a = 0, max_b = 0;
    for (int i = 0; i < (int)(30 * 62.5f); i++) {
      a.set_inputs(in); a.update(16); a.render(f); max_a = std::max(max_a, a.count());
      b.set_inputs(i < 600 ? sh : in); b.update(16); b.render(f); max_b = std::max(max_b, b.count());
    }
    printf("Sternschnuppen: ruhig %d gestartet (davon gross %d), geschuettelt %d\n", a.spawned_, a.spawned_big_, b.spawned_);
    CHECK(a.spawned_ >= 4);
    CHECK(a.spawned_big_ >= 1);
    CHECK(b.spawned_ > a.spawned_ * 3);
    // Schweif sichtbar: ein heller Kopf und schwaechere Zellen dahinter
    CHECK(b.lit() > 0);
    printf("Sternschnuppen: %.3f ms je Bild\n", ms_render(b, 100));
  }

  // --- Determinismus
  for (const char *n : {"supernova", "planet", "sternschnuppen"}) {
    auto a = make_by_name(n, pi_layout::blocks), b = make_by_name(n, pi_layout::blocks);
    Frame fa, fb;
    for (int i = 0; i < 300; i++) { a->set_inputs(in); a->update(16); a->render(fa); b->set_inputs(in); b->update(16); b->render(fb); }
    CHECK(std::memcmp(fa.data(), fb.data(), (size_t)W * H * 3) == 0);
  }

  printf(g_fail ? "%d FEHLER\n" : "test_cosmos: alles ok\n", g_fail);
  return g_fail ? 1 : 0;
}
