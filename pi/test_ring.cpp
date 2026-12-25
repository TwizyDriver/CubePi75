// Test: Musikkreis (bunter Ring, Zacken je Frequenzband, Schlag, Ruhezustand, Spiegelung, alle Flaechen gleich, Zeit je Bild).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "anim.h"
#include "pi_layout.h"
#include "registry.h"
#include "viz.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static void run(MusicRing &a, Inputs &in, float seconds, Frame &f) {
  const int n = (int)(seconds * 1000.0f / 16.0f);
  for (int i = 0; i < n; i++) { a.set_inputs(in); a.update(16); a.render(f); }
}
static int lit(Frame &f, int face, int thr) {
  PanelMap pm[6]; make_panel_maps(pi_layout::blocks, pm);
  int n = 0;
  const PanelMap &m = pm[face];
  for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) {
    const uint8_t *p = f.raw() + m.base + v * m.dv + u * m.du;
    if (p[0] > thr || p[1] > thr || p[2] > thr) n++;
  }
  return n;
}
static long sum(Frame &f, int face) {
  PanelMap pm[6]; make_panel_maps(pi_layout::blocks, pm);
  long s = 0;
  const PanelMap &m = pm[face];
  for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) {
    const uint8_t *p = f.raw() + m.base + v * m.dv + u * m.du;
    s += p[0] + p[1] + p[2];
  }
  return s;
}
static const uint8_t *px(Frame &f, int face, int u, int v) {
  PanelMap pm[6]; make_panel_maps(pi_layout::blocks, pm);
  const PanelMap &m = pm[face];
  return f.raw() + m.base + v * m.dv + u * m.du;
}

int main() {
  {
    auto a = make_by_name("musikkreis", pi_layout::blocks);
    CHECK(a != nullptr);
    CHECK(dynamic_cast<MusicRing *>(a.get()) != nullptr);
  }
  // Stille: ein ruhiger Ring ist zu sehen, der Hintergrund bleibt echtes Schwarz, die Ecken sind dunkel
  {
    MusicRing a(pi_layout::blocks);
    Inputs in;
    Frame f;
    run(a, in, 2.0f, f);
    const int n = lit(f, 0, 30);
    printf("Stille: %d helle Pixel je Flaeche, Radius unten %.1f oben %.1f\n", n, a.radius_at(0.0f), a.radius_at(1.0f));
    CHECK(n > 150 && n < 1500);
    CHECK(px(f, 0, 0, 0)[0] == 0 && px(f, 0, 0, 0)[1] == 0 && px(f, 0, 0, 0)[2] == 0);
    CHECK(px(f, 0, 63, 63)[0] == 0 && px(f, 0, 63, 63)[1] == 0 && px(f, 0, 63, 63)[2] == 0);
    CHECK(a.radius_at(0.5f) < 14.0f);
    int dark = 0;
    for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) { const uint8_t *p = px(f, 0, u, v); if (!p[0] && !p[1] && !p[2]) dark++; }
    CHECK(dark > 2000);
  }
  // Bass unten, Hoehen oben: nur die tiefen Baender voll -> Zacken unten gross, oben klein; Ring links/rechts gespiegelt
  {
    MusicRing a(pi_layout::blocks);
    Inputs in;
    for (int b = 0; b < 4; b++) in.bands[b] = 1.0f;
    in.level = 0.6f;
    Frame f;
    run(a, in, 1.0f, f);
    const float lo = a.radius_at(0.05f), hi = a.radius_at(0.9f);
    printf("Bass: Radius unten %.1f, oben %.1f\n", lo, hi);
    CHECK(lo > hi + 8.0f);
    CHECK(lo <= 29.6f && a.radius_at(0.0f) <= 29.6f);
    // Spiegelung an der Diagonale (u,v) <-> (v,u)
    int diff = 0;
    for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) {
      const uint8_t *p = px(f, 0, u, v), *q = px(f, 0, v, u);
      if (std::abs(p[0] - q[0]) > 2 || std::abs(p[1] - q[1]) > 2 || std::abs(p[2] - q[2]) > 2) diff++;
    }
    CHECK(diff < 40);
    // alle sechs Flaechen zeigen gleich viel Licht
    const long s0 = sum(f, 0);
    for (int fc = 1; fc < 6; fc++) CHECK(sum(f, fc) == s0);
    CHECK(s0 > 0);
    // nichts ausserhalb des Kreises (Ecken schwarz)
    CHECK(px(f, 0, 0, 0)[0] == 0 && px(f, 0, 63, 0)[2] == 0 && px(f, 0, 0, 63)[1] == 0);
  }
  // lauter = mehr Licht; Schlag = kurzer Blitz mit Abklingen; Farben wandern (Farbton dreht sich)
  {
    MusicRing a(pi_layout::blocks);
    Inputs in;
    for (int b = 0; b < 16; b++) in.bands[b] = 0.2f;
    in.level = 0.2f;
    Frame f;
    run(a, in, 1.0f, f);
    const long leise = sum(f, 0);
    for (int b = 0; b < 16; b++) in.bands[b] = 0.9f;
    in.level = 0.9f;
    run(a, in, 1.0f, f);
    const long laut = sum(f, 0);
    printf("Helligkeit leise %ld, laut %ld\n", leise, laut);
    CHECK(laut > leise * 1.3);
    in.beat_id++;
    a.set_inputs(in); a.update(16); a.render(f);
    const long blitz = sum(f, 0);
    run(a, in, 1.0f, f);
    const long danach = sum(f, 0);
    printf("Schlag: Blitz %ld, danach %ld\n", blitz, danach);
    CHECK(blitz > danach);
    // Farbton dreht sich: nach 5 s anderes Bild
    Frame g; run(a, in, 5.0f, g);
    int diff = 0;
    for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) { const uint8_t *p = px(f, 0, u, v), *q = px(g, 0, u, v); if (std::abs(p[0] - q[0]) + std::abs(p[1] - q[1]) + std::abs(p[2] - q[2]) > 60) diff++; }
    CHECK(diff > 200);
  }
  // Zeit je Bild (Pi 3B+ ist ca. 10x langsamer: hier deutlich unter 1 ms)
  {
    MusicRing a(pi_layout::blocks);
    Inputs in;
    for (int b = 0; b < 16; b++) in.bands[b] = 0.5f;
    in.level = 0.5f;
    Frame f;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 300; i++) { a.set_inputs(in); a.update(16); a.render(f); }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 300.0;
    printf("Musikkreis: %.3f ms je Bild\n", ms);
    CHECK(ms < 3.0);
  }
  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Musikkreis in Ordnung\n");
  return 0;
}
