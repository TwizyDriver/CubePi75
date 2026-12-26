// Test: Bewegungseffekte fuer eigene Bilder (bildmotion.h): ohne Effekt unveraendert, jeder Effekt beginnt mit dem unveraenderten Bild,
// die Ablaeufe (Staub, Explosion, Wirbel, Glitch) loesen das Bild ganz auf und setzen es wieder zusammen, Zufall wechselt die Szenen
// ohne Sprung, die Rechenzeit je Bild.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>

#include "bildmotion.h"
#include "skin.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;
using namespace cube::bild;

static constexpr int N = BildMotion::kCells;

// Testbild: Schachbrett aus farbigen Feldern auf der ganzen Haut
static std::vector<uint8_t> make_src() {
  std::vector<uint8_t> s((size_t)N * 3, 0);
  SkinGeo sk;
  for (int c = 0; c < N; c++) {
    float p[3];
    sk.cell_pos(c, p);
    const int cx = (int)std::floor((p[0] + 1.0f) * 2.5f), cy = (int)std::floor((p[1] + 1.0f) * 2.5f), cz = (int)std::floor((p[2] + 1.0f) * 2.5f);
    if (((cx + cy + cz) & 1) == 0) {
      s[(size_t)c * 3] = (uint8_t)(90 + 60 * (p[0] + 1));
      s[(size_t)c * 3 + 1] = (uint8_t)(90 + 60 * (p[1] + 1));
      s[(size_t)c * 3 + 2] = (uint8_t)(90 + 60 * (p[2] + 1));
    }
  }
  return s;
}

static long energy(const std::vector<uint8_t> &v) {
  long e = 0;
  for (uint8_t b : v) e += b;
  return e;
}
static int lit_cells(const std::vector<uint8_t> &v) {
  int n = 0;
  for (int c = 0; c < N; c++) if (std::max(v[(size_t)c * 3], std::max(v[(size_t)c * 3 + 1], v[(size_t)c * 3 + 2])) > 20) n++;
  return n;
}
// Zellen, die sich um mehr als tol unterscheiden
static int diff_cells(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b, int tol) {
  int n = 0;
  for (int c = 0; c < N; c++) {
    int d = 0;
    for (int i = 0; i < 3; i++) d = std::max(d, std::abs((int)a[(size_t)c * 3 + i] - (int)b[(size_t)c * 3 + i]));
    if (d > tol) n++;
  }
  return n;
}

// Zeit auf einen Wert setzen (in kleinen Schritten, wie im Betrieb)
static void run_to(BildMotion &m, float t) {
  while (m.scene_time() + 0.0001f < t) {
    const float rest = t - m.scene_time();
    m.step(rest < 0.016f ? rest : 0.016f);
    if (rest < 0.0005f) break;
  }
}

int main() {
  const std::vector<uint8_t> src = make_src();
  std::vector<uint8_t> dst((size_t)N * 3);
  const int src_lit = lit_cells(src);
  const long src_e = energy(src);
  CHECK(src_lit > 4000 && src_lit < N - 4000);

  // Namen
  for (int i = 0; i < kMvCount; i++) CHECK(std::strlen(mv_name(i)) > 3);
  CHECK(std::strcmp(mv_name(kMvDust), "Staub") == 0);

  // ohne Effekt unveraendert, auch nach langer Zeit
  {
    BildMotion m;
    m.set(kMvNone);
    for (int i = 0; i < 100; i++) m.step(0.05f);
    m.apply(src.data(), dst.data());
    CHECK(dst == src);
    m.set(99);   // ungueltig = keine
    CHECK(m.selected() == 0);
  }

  // jeder Effekt: Start unveraendert (Pulsieren beginnt mit einem Herzschlag-Abfall und wird hier ausgenommen)
  for (int e = kMvSpin; e <= kMvShine; e++) {
    if (e == kMvPulse || e == kMvWave) continue;
    BildMotion m;
    m.set(e);
    m.apply(src.data(), dst.data());
    const int bad = diff_cells(src, dst, 3);
    if (bad > 0) printf("  %s: %d Zellen weichen zu Beginn ab\n", mv_name(e), bad);
    CHECK(bad == 0);
  }

  // jeder Effekt: bleibt ueber 60 s im Bereich (nicht leer ausser in der Luecke der Ablaeufe, keine Ueberhelligkeit) und zeigt Bewegung
  for (int e = kMvSpin; e <= kMvShine; e++) {
    BildMotion m;
    m.set(e);
    std::vector<uint8_t> prev = src;
    int moved = 0, nonempty = 0, samples = 0;
    long emax = 0;
    for (int i = 0; i < 1200; i++) {   // 60 s in 50-ms-Schritten
      m.step(0.05f);
      if (i % 4 != 0) continue;
      m.apply(src.data(), dst.data());
      samples++;
      if (lit_cells(dst) > 0) nonempty++;
      emax = std::max(emax, energy(dst));
      if (diff_cells(prev, dst, 8) > 50) moved++;
      prev = dst;
    }
    printf("  %-10s Bewegung in %d/%d Stichproben, nicht leer in %d\n", mv_name(e), moved, samples, nonempty);
    CHECK(moved > samples / 6);
    CHECK(nonempty >= samples / 2);
    CHECK(emax < src_e * 3 / 2);
  }

  // Drehen: das Bild bleibt beim Drehen etwa gleich hell (Neuabtastung), nach einer vollen Runde wieder da
  {
    BildMotion m;
    m.set(kMvSpin);
    for (float t : {1.0f, 2.3f, 4.0f, 5.5f}) {
      run_to(m, t);
      m.apply(src.data(), dst.data());
      const double r = (double)energy(dst) / (double)src_e;
      CHECK(r > 0.8 && r < 1.2);
    }
    run_to(m, 2.0f * 3.14159265f / 0.9f - 0.002f);
    m.apply(src.data(), dst.data());
    CHECK(diff_cells(src, dst, 40) < N / 25);
  }

  // Ablaeufe: Bild steht, loest sich ganz auf, ist in der Luecke leer, setzt sich wieder zusammen
  struct Cy { int e; float hold, out, gap, in; };
  const Cy cys[] = {{kMvDust, 3.0f, 3.8f, 0.6f, 3.6f}, {kMvExplode, 3.0f, 1.6f, 0.7f, 2.4f}, {kMvSwirl, 3.0f, 2.2f, 0.4f, 2.2f}, {kMvGlitch, 3.2f, 1.8f, 0.5f, 1.6f}};
  for (const Cy &c : cys) {
    BildMotion m;
    m.set(c.e);
    run_to(m, c.hold * 0.5f);
    CHECK(m.progress() == 0.0f);
    if (c.e != kMvGlitch) {   // beim Glitch gibt es im Stand kurze Aussetzer
      m.apply(src.data(), dst.data());
      CHECK(diff_cells(src, dst, 3) == 0);
    }
    run_to(m, c.hold + c.out * 0.5f);
    const float pm = m.progress();
    CHECK(pm > 0.3f && pm < 0.7f);
    m.apply(src.data(), dst.data());
    const long em = energy(dst);
    printf("  %-10s Mitte des Aufloesens: Energie %.0f %% des Bildes, %d Zellen hell\n", mv_name(c.e), 100.0 * em / src_e, lit_cells(dst));
    CHECK(em < src_e * 9 / 10);
    CHECK(em > 0);
    run_to(m, c.hold + c.out + c.gap * 0.5f);
    CHECK(m.progress() == 1.0f);
    m.apply(src.data(), dst.data());
    CHECK(lit_cells(dst) == 0);
    // Zusammensetzen: bei gleichem Fortschritt dasselbe Bild wie beim Aufloesen (rueckwaerts abgespielt)
    BildMotion o;
    o.set(c.e);
    run_to(o, c.hold + c.out * 0.4f);
    const float po = o.progress();
    std::vector<uint8_t> a((size_t)N * 3), b((size_t)N * 3);
    o.apply(src.data(), a.data());
    BildMotion i2;
    i2.set(c.e);
    run_to(i2, c.hold + c.out + c.gap + c.in * (1.0f - po));
    CHECK(std::fabs(i2.progress() - po) < 0.02f);
    i2.apply(src.data(), b.data());
    if (c.e != kMvGlitch) CHECK(diff_cells(a, b, 40) < N / 20);   // beim Glitch wuerfelt jeder Zeitschlitz anders
    // danach wieder das Bild
    run_to(m, c.hold + c.out + c.gap + c.in * 0.9f);
    CHECK(m.progress() > 0.0f);
    for (int k = 0; k < 400 && m.scene_time() > 1.0f; k++) m.step(0.016f);   // ueber das Ende des Durchlaufs: beginnt von vorn
    CHECK(m.scene_time() < 1.0f);
    CHECK(m.progress() == 0.0f);
  }

  // Staub: zerfallene Teilchen liegen verstreut (nicht mehr die alten Zellen) und es bleibt Staub uebrig
  {
    BildMotion m;
    m.set(kMvDust);
    run_to(m, 3.0f + 3.8f * 0.6f);
    m.apply(src.data(), dst.data());
    const int lit = lit_cells(dst);
    CHECK(lit > 100);
    CHECK(diff_cells(src, dst, 20) > N / 8);
  }

  // Zufall: wechselt ueber die Zeit durch alle Szenen, jede beginnt mit dem unveraenderten Bild
  {
    BildMotion m;
    m.set(kMvRandom, 7);
    std::set<int> seen;
    int changes = 0, last = m.scene();
    CHECK(last >= kMvSpin && last <= kMvShine);
    for (int i = 0; i < 6000; i++) {   // 300 s
      m.step(0.05f);
      if (m.scene() != last) {
        last = m.scene();
        changes++;
        seen.insert(last);
        m.apply(src.data(), dst.data());
        const int bad = diff_cells(src, dst, 6);
        if (bad > 0) printf("  Zufall: Szene %s beginnt mit %d abweichenden Zellen\n", mv_name(last), bad);
        CHECK(bad == 0);
      }
    }
    printf("  Zufall: %d Wechsel, %zu verschiedene Effekte\n", changes, seen.size());
    CHECK(changes >= 8);
    CHECK(seen.size() >= 6);
  }

  // Rechenzeit je Bild (PC; der Pi 3B+ braucht etwa das Drei- bis Fuenffache)
  for (int e = kMvSpin; e <= kMvShine; e++) {
    BildMotion m;
    m.set(e);
    double worst = 0, sum = 0;
    int n = 0;
    for (int i = 0; i < 400; i++) {
      m.step(0.04f);
      const auto t0 = std::chrono::steady_clock::now();
      m.apply(src.data(), dst.data());
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      worst = std::max(worst, ms);
      sum += ms;
      n++;
    }
    printf("  %-10s Rechenzeit im Mittel %.2f ms, laengstes Bild %.2f ms\n", mv_name(e), sum / n, worst);
    CHECK(sum / n < 4.0);
  }

  if (g_fail == 0) printf("Bild-Bewegungen in Ordnung\n");
  return g_fail ? 1 : 0;
}
