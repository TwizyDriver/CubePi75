// Test: Sand folgt der Schwerkraft aus set_inputs (IMU/Simulation), kippt nicht von selbst und reagiert auf Schuetteln.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "anim.h"
#include "pi_layout.h"
#include "sand.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

// mittlere Position aller Koerner entlang der Richtung d (3D-Schwerpunktnaeherung ueber depth(): groesser = tiefer)
static double mean_depth(const cube::Sand &s) {
  double sum = 0; long n = 0;
  for (int i = 0; i < cube::Sand::CELLS; i++) if (s.has_grain(i)) { sum += s.depth(i); n++; }
  return n ? sum / n : 0;
}

int main() {
  cube::Sand s(pi_layout::blocks, 7);
  CHECK(!s.external_gravity());
  cube::Inputs in;
  const float dirs[3][3] = {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}};
  double md[3];
  for (int k = 0; k < 3; k++) {
    for (int i = 0; i < 3; i++) in.down[i] = dirs[k][i];
    in.shake = 0;
    for (int t = 0; t < 1500; t++) { s.set_inputs(in); s.update(16); }
    md[k] = mean_depth(s);
    CHECK(s.external_gravity());
    CHECK(std::fabs(s.g_[0] - dirs[k][0]) < 1e-4f && std::fabs(s.g_[1] - dirs[k][1]) < 1e-4f && std::fabs(s.g_[2] - dirs[k][2]) < 1e-4f);
  }
  printf("Mittlere Tiefe nach 24 s je Richtung: %.3f %.3f %.3f\n", md[0], md[1], md[2]);
  // nach dem Drehen sammelt sich der Sand wieder in der neuen Richtung: dort ist die mittlere Tiefe jeweils gross (Schwellwert grob)
  CHECK(md[0] > 0.3 && md[1] > 0.3 && md[2] > 0.3);
  // Richtung bleibt bei fester Eingabe stehen (kein Eigenkippen)
  const float g0 = s.g_[0], g1 = s.g_[1], g2 = s.g_[2];
  for (int t = 0; t < 300; t++) { s.set_inputs(in); s.update(16); }
  CHECK(s.g_[0] == g0 && s.g_[1] == g1 && s.g_[2] == g2);
  // Schuetteln verstaerkt die Schwerkraft (Sand wird schneller bewegt)
  for (int t = 0; t < 600; t++) { s.set_inputs(in); s.update(16); }
  const float calm = s.kinetic();
  in.shake = 1.0f;
  float peak = 0;
  for (int t = 0; t < 120; t++) {
    in.down[0] = (t & 4) ? 1.0f : -1.0f; in.down[1] = 0; in.down[2] = 0;  // Richtung zittert wie beim Schuetteln
    s.set_inputs(in); s.update(16);
    if (s.kinetic() > peak) peak = s.kinetic();
  }
  printf("Bewegung ruhig %.4f, beim Schuetteln (Spitze) %.4f\n", calm, peak);
  CHECK(peak > calm * 3 + 0.01f);
  {  // ohne Emblem: keine Waende, Sand fuellt die Ecke bis zu einer waagerechten Hoehe (Koerner liegen tiefer als alle freien Felder darueber, grob)
    cube::Sand f(pi_layout::blocks, 7, 600, false);
    f.set_recycle(0);  // ohne Endlosschleife: sonst fallen immer Koerner von oben
    cube::Inputs ci;  // Ruhelage: Ecke unten
    for (int t = 0; t < 62 * 40; t++) { f.set_inputs(ci); f.update(16); }
    int walls = 0;
    for (int i = 0; i < cube::Sand::CELLS; i++) walls += f.cell_[i] == cube::Sand::kWall;
    CHECK(walls == 0 && f.grains() == 3600);
    float min_grain = 1e9f, max_hole = -1e9f;
    int above = 0;
    for (int i = 0; i < cube::Sand::CELLS; i++) {
      const float d = f.depth(i);
      if (f.has_grain(i)) min_grain = std::min(min_grain, d);
      else if (d > max_hole) max_hole = d;
    }
    for (int i = 0; i < cube::Sand::CELLS; i++) if (f.has_grain(i) && f.depth(i) < max_hole - 0.4f) above++;
    printf("sandflach: flachstes Korn %.2f, tiefstes freies Feld %.2f, Koerner mehr als 0,4 ueber dem tiefsten Loch: %d\n", min_grain, max_hole, above);
    CHECK(above < 40);
  }
  {  // mit Sensor (has_acc): Richtung und Betrag der Beschleunigung gelten, nicht die geglaettete Schwerkraft
    cube::Sand w(pi_layout::blocks, 7);
    cube::Inputs ai;
    ai.has_acc = true;
    ai.acc[0] = 0; ai.acc[1] = -2.0f; ai.acc[2] = 0;
    w.set_inputs(ai);
    CHECK(std::fabs(w.g_[1] + 1.0f) < 1e-4f && w.external_gravity());
  }
  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Sand in Ordnung\n");
  return 0;
}
