// Test: Reaktion-Diffusion, Lorenz, Voronoi, Glasfaser, Reaktorkern.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "anim.h"
#include "gen.h"
#include "pi_layout.h"
#include "registry.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static double ms_render(SkinShow &a, int n) {
  Frame f; Inputs in; double t = 0;
  for (int i = 0; i < n; i++) {
    a.set_inputs(in);
    const auto t0 = std::chrono::steady_clock::now();
    a.update(16); a.render(f);
    t += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }
  return t / n;
}
static long total(const SkinShow &a) { long s = 0; for (uint8_t v : a.rgb_) s += v; return s; }

int main() {
  for (const char *n : {"reaktion", "lorenz", "voronoi", "glasfaser", "reaktorkern"}) {
    auto a = make_by_name(n, pi_layout::blocks);
    CHECK(a != nullptr);
    CHECK(dynamic_cast<SkinShow *>(a.get()) != nullptr);
  }
  Frame f;
  Inputs in;

  // --- Reaktion
  {
    Reaction r(pi_layout::blocks, 3);
    for (int i = 0; i < 600; i++) { r.set_inputs(in); r.update(16); r.render(f); }
    printf("Reaktion: mittleres B %.3f, Varianz %.4f (Preset %d)\n", r.mean_b(), r.var_b(), r.preset_);
    CHECK(r.mean_b() > 0.02f && r.mean_b() < 0.45f);
    CHECK(r.var_b() > 0.004f);                       // ein Muster, kein einheitliches Feld
    CHECK(std::isfinite(r.mean_b()));
    // Neues Muster nach 70 s
    const int p0 = r.preset_;
    for (int i = 0; i < (int)(75 * 62.5f); i++) { r.set_inputs(in); r.update(16); }
    CHECK(r.preset_ != p0);
    printf("Reaktion: %.3f ms je Bild\n", ms_render(r, 100));
  }

  // --- Lorenz
  {
    Lorenz l(pi_layout::blocks, 3);
    float maxabs = 0;
    for (int i = 0; i < 2000; i++) {
      l.set_inputs(in); l.update(16); l.render(f);
      for (auto &t : l.trail_) maxabs = std::max(maxabs, std::max(std::fabs(t.x), std::max(std::fabs(t.y), std::fabs(t.z))));
    }
    printf("Lorenz: max |Koordinate| %.1f, Spur %zu Punkte, lit %d\n", maxabs, l.trail_[0].pts.size() / 3, l.lit());
    CHECK(maxabs < 80.0f && std::isfinite(maxabs));
    CHECK(l.trail_[0].pts.size() / 3 == (size_t)Lorenz::kLen);
    CHECK(l.lit() > 1500);
    // die drei Faeden laufen auseinander
    const float dx = l.trail_[0].x - l.trail_[1].x, dy = l.trail_[0].y - l.trail_[1].y;
    CHECK(std::sqrt(dx * dx + dy * dy) > 0.5f);
    printf("Lorenz: %.3f ms je Bild\n", ms_render(l, 100));
  }

  // --- Voronoi
  {
    Voronoi v(pi_layout::blocks, 3);
    v.set_inputs(in); v.update(16); v.render(f);
    printf("Voronoi: Membranzellen %d\n", v.edge_cells_);
    CHECK(v.edge_cells_ > 800 && v.edge_cells_ < 8000);
    CHECK(v.lit() == SkinGeo::CELLS);
    const float s0 = v.seed_dir_[0][0];
    for (int i = 0; i < 1000; i++) { v.set_inputs(in); v.update(16); }
    CHECK(std::fabs(v.seed_dir_[0][0] - s0) > 0.01f);   // Kerne wandern
    for (int i = 0; i < Voronoi::kSeeds; i++) { const float *d = v.seed_dir_[i]; CHECK(std::fabs(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] - 1.0f) < 1e-3f); }
    printf("Voronoi: %.3f ms je Bild\n", ms_render(v, 100));
  }

  // --- Glasfaser
  {
    FiberNet n(pi_layout::blocks, 3);
    for (int i = 0; i < 600; i++) { n.set_inputs(in); n.update(16); n.render(f); }
    printf("Glasfaser: %zu Kanten, %zu Pulse, Ankuenfte %ld, lit %d\n", n.edges_.size(), n.pulses_.size(), n.arrivals_, n.lit());
    CHECK(n.edges_.size() >= 24 && n.edges_.size() <= 72);
    CHECK(n.arrivals_ > 30);
    CHECK(n.lit() > 1500);
    for (const auto &p : n.pulses_) { CHECK(p.s >= 0 && p.s <= 1.0f); CHECK(p.edge >= 0 && p.edge < (int)n.edges_.size()); }
    printf("Glasfaser: %.3f ms je Bild\n", ms_render(n, 100));
  }

  // --- Reaktorkern
  {
    ReactorCore r(pi_layout::blocks, 3);
    float h_early = 0, h_late = 0;
    long b_early = 0, b_late = 0;
    int ph_seen[3] = {0, 0, 0};
    const int cycles0 = r.cycles_;
    for (int i = 0; i < (int)(75 * 62.5f); i++) {
      r.set_inputs(in); r.update(16); r.render(f);
      ph_seen[r.phase()]++;
      if (r.cyc_ > 3 && r.cyc_ < 3.1f) { h_early = r.heat(); b_early = total(r); }
      if (r.cyc_ > ReactorCore::kBuild - 3 && r.cyc_ < ReactorCore::kBuild - 2.9f) { h_late = r.heat(); b_late = total(r); }
    }
    printf("Reaktorkern: Hitze %.2f -> %.2f, Helligkeit %ld -> %ld, Phasen %d/%d/%d, Zyklen %d\n", h_early, h_late, b_early, b_late, ph_seen[0], ph_seen[1], ph_seen[2], r.cycles_ - cycles0);
    CHECK(h_late > h_early + 0.3f);
    CHECK(b_early > 20000);  // schon in den ersten Sekunden deutlich sichtbar (nicht fast schwarz)
    CHECK(b_late > b_early * 1.2);
    CHECK(ph_seen[0] > 0 && ph_seen[1] > 0 && ph_seen[2] > 0);
    CHECK(r.cycles_ - cycles0 == 1);
    // Schuetteln heizt schneller
    ReactorCore a(pi_layout::blocks, 3), b(pi_layout::blocks, 3);
    Inputs sh; sh.shake = 1.0f;
    for (int i = 0; i < 625; i++) { a.set_inputs(in); a.update(16); b.set_inputs(sh); b.update(16); }
    CHECK(b.heat() > a.heat());
    printf("Reaktorkern: %.3f ms je Bild\n", ms_render(r, 100));
  }

  // --- Determinismus
  for (const char *n : {"reaktion", "lorenz", "voronoi", "glasfaser", "reaktorkern"}) {
    auto a = make_by_name(n, pi_layout::blocks), b = make_by_name(n, pi_layout::blocks);
    Frame fa, fb;
    for (int i = 0; i < 200; i++) { a->set_inputs(in); a->update(16); a->render(fa); b->set_inputs(in); b->update(16); b->render(fb); }
    CHECK(std::memcmp(fa.data(), fb.data(), (size_t)W * H * 3) == 0);
  }

  printf(g_fail ? "%d FEHLER\n" : "test_gen: alles ok\n", g_fail);
  return g_fail ? 1 : 0;
}
