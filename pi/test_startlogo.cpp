// Test: Start-Animation (Logo-Wuerfel, Schriftzug). Abschnitte, Helligkeit, Farben, Wiederholung, Zeit je Bild.
#include <chrono>
#include <cmath>
#include <cstdio>

#include "pi_layout.h"
#include "registry.h"
#include "startlogo.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static int lit(const Frame &f, int thresh = 30) {
  int n = 0;
  for (int i = 0; i < W * H; i++) n += std::max(f.data()[3 * i], std::max(f.data()[3 * i + 1], f.data()[3 * i + 2])) > thresh;
  return n;
}
static int maxv(const Frame &f) {
  int m = 0;
  for (int i = 0; i < W * H * 3; i++) m = std::max(m, (int)f.data()[i]);
  return m;
}

int main() {
  auto a = make_by_name("startlogo", pi_layout::blocks);
  CHECK(a != nullptr);
  StartLogo *s = dynamic_cast<StartLogo *>(a.get());
  CHECK(s != nullptr);
  Frame f;
  // Zeitleiste: aus, Aufbau, Logo voll, Pause, Cube, Pause, Pi75, Pause, Version, Ende
  struct Pt { float t; int min_lit, max_lit; };
  const Pt pts[] = {{0.02f, 0, 400}, {1.0f, 300, 9000}, {3.0f, 1500, 9000}, {3.95f, 0, 0}, {5.2f, 300, 4000}, {6.2f, 0, 0}, {7.6f, 300, 4000}, {8.4f, 0, 0}, {9.6f, 150, 4000}};
  for (const Pt &p : pts) {
    s->set_time(p.t);
    s->update(0);
    s->render(f);
    const int n = lit(f);
    printf("t=%.2f s: %d helle Pixel, Maximum %d\n", p.t, n, maxv(f));
    CHECK(n >= p.min_lit && n <= p.max_lit);
  }
  // alle sechs Flaechen zeigen dasselbe Bild (gleiche Anzahl heller Pixel, kleine Abweichung durch die Raster-Lage erlaubt)
  s->set_time(3.0f); s->update(0); s->render(f);
  int per[6] = {};
  for (int fc = 0; fc < 6; fc++)
    for (int y = 0; y < FACE; y++)
      for (int x = 0; x < FACE; x++) { const Rgb c = f.get_phys(fc, x, y); per[fc] += std::max(c.r, std::max(c.g, c.b)) > 30; }
  printf("helle Pixel je Flaeche (Logo): %d %d %d %d %d %d\n", per[0], per[1], per[2], per[3], per[4], per[5]);
  for (int fc = 1; fc < 6; fc++) CHECK(std::abs(per[fc] - per[0]) < per[0] / 6);
  // innerhalb der Raute: nie ein Pixel an den Ecken des Panels (Logo bleibt in der Mitte)
  for (int fc = 0; fc < 6; fc++) {
    const Rgb c = f.get_phys(fc, 0, 0), d = f.get_phys(fc, 63, 63);
    CHECK(std::max(c.r, std::max(c.g, c.b)) < 5 && std::max(d.r, std::max(d.g, d.b)) < 5);
  }
  // Ablauf mit update(): fertig nach kTotal, danach Wiederholung von vorn
  {
    StartLogo t2(pi_layout::blocks);
    int n = 0;
    while (!t2.finished() && n < 2000) { t2.update(16); n++; }
    printf("fertig nach %.2f s (%d Bilder)\n", n * 0.016f, n);
    CHECK(t2.finished() && n * 16 >= (int)(StartLogo::kTotal * 1000) - 16 && n * 16 <= (int)(StartLogo::kTotal * 1000) + 32);
    CHECK(t2.time() < 0.5f);
  }
  // Zeit je Bild
  {
    StartLogo t3(pi_layout::blocks);
    const auto t0 = std::chrono::steady_clock::now();
    const int N = 200;
    for (int i = 0; i < N; i++) { t3.set_time(0.5f + 0.04f * (i % 90)); t3.render(f); }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / N;
    printf("Zeit je Bild: %.2f ms (PC)\n", ms);
    CHECK(ms < 20.0);
  }
  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Startlogo in Ordnung\n");
  return 0;
}
