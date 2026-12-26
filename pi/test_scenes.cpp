// Prueft Kantenlauf, Wuerfeln, Tageshimmel und Wetterszene (anim/scenes.*).
#include <cmath>
#include <cstdio>
#include <set>

#include "anim.h"
#include "pi_layout.h"
#include "scenes.h"

using namespace cube;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FEHLER Zeile %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static double mean_lum(Frame &f) {
  double s = 0;
  const uint8_t *p = f.raw();
  for (int i = 0; i < 384 * 64 * 3; i++) s += p[i];
  return s / (384 * 64 * 3);
}
static double stddev(Frame &f) {
  const double m = mean_lum(f);
  double s = 0;
  const uint8_t *p = f.raw();
  for (int i = 0; i < 384 * 64 * 3; i++) s += (p[i] - m) * (p[i] - m);
  return std::sqrt(s / (384 * 64 * 3));
}

int main() {
  Frame f;
  // --- Kantenlauf: Laeufer bleiben auf den Kanten und kehren nie sofort um
  {
    EdgeRun e(pi_layout::blocks, 3);
    Inputs in;
    e.set_inputs(in);
    bool on_edge = true, no_reverse = true;
    int prev_a[EdgeRun::kRunners][3];
    for (int i = 0; i < EdgeRun::kRunners; i++) for (int k = 0; k < 3; k++) { prev_a[i][k] = e.r_[i].a[k]; }
    int switches = 0;
    for (int it = 0; it < 4000; it++) {
      in.shake = (it % 700) < 100 ? 1.0f : 0.0f;
      e.set_inputs(in);
      e.update(16);
      for (int i = 0; i < EdgeRun::kRunners; i++) {
        float q[3];
        e.position(e.r_[i], q);
        int ones = 0;
        for (int k = 0; k < 3; k++) { if (std::fabs(std::fabs(q[k]) - 1.0f) < 1e-3f) ones++; if (std::fabs(q[k]) > 1.0001f) on_edge = false; }
        if (ones < 2) on_edge = false;
        bool changed = false;
        for (int k = 0; k < 3; k++) if (e.r_[i].a[k] != prev_a[i][k]) changed = true;
        if (changed) {
          switches++;
          // neue Kante darf nicht zurueck zur vorherigen Anfangsecke fuehren
          bool back = true;
          for (int k = 0; k < 3; k++) if (e.r_[i].b[k] != prev_a[i][k]) back = false;
          if (back) no_reverse = false;
          for (int k = 0; k < 3; k++) { prev_a[i][k] = e.r_[i].a[k]; }
        }
      }
    }
    CHECK(on_edge, "Laeufer verlassen die Kanten");
    CHECK(no_reverse, "Laeufer kehrt auf der Kante um");
    printf("Kantenlauf: %d Kantenwechsel in 64 s\n", switches);
    CHECK(switches > 40, "zu wenige Kantenwechsel (%d)", switches);
    e.render(f);
    const double m = mean_lum(f);
    CHECK(m > 2.0 && m < 60.0, "Kantenlauf Helligkeit %.1f", m);
    // Rand der Flaeche leuchtet staerker als die Mitte
    const uint8_t *px = f.raw();
    const int mid = (32 * W + 32) * 3, edge = (0 * W + 32) * 3;
    CHECK(px[edge + 2] > px[mid + 2], "Kante nicht heller als Mitte");
  }
  // --- Wuerfeln
  {
    DiceRoll d(pi_layout::blocks, 5);
    Inputs in;
    d.set_inputs(in);
    CHECK(d.state() == 1, "startet nicht mit Rollen");
    std::set<int> seen;
    bool opp = true, range = true, res_ok = true;
    for (int n = 0; n < 400; n++) {
      d.roll();
      for (int i = 0; i < 200 && d.state() == 1; i++) d.update(16);
      CHECK(d.state() == 0, "Rollen endet nicht");
      for (int fc = 0; fc < 3; fc++) {
        if (d.value(fc) + d.value(fc + 3) != 7) opp = false;
        if (d.value(fc) < 1 || d.value(fc) > 6) range = false;
      }
      if (d.result() != d.value(d.top_face())) res_ok = false;
      seen.insert(d.result());
    }
    CHECK(opp, "gegenueberliegende Seiten ergeben nicht 7");
    CHECK(range, "Augenzahl ausserhalb 1..6");
    CHECK(res_ok, "Ergebnis passt nicht zur obersten Flaeche");
    CHECK(seen.size() == 6, "nicht alle Augenzahlen gewuerfelt (%d)", (int)seen.size());
    // Kippen: oben ist +z (Flaeche 2)
    in.down[0] = 0; in.down[1] = 0; in.down[2] = -1;
    d.set_inputs(in);
    d.update(16);
    CHECK(d.top_face() == 2, "oben falsch erkannt (%d)", d.top_face());
    // Schuetteln loest Rollen aus (nach Abkuehlzeit)
    for (int i = 0; i < 200; i++) d.update(16);
    in.shake = 1.0f;
    d.set_inputs(in);
    d.update(16);
    CHECK(d.state() == 1, "Schuetteln rollt nicht");
    in.shake = 0;
    d.set_inputs(in);
    // Selbstrollen nach der Wartezeit
    for (int i = 0; i < 400 && d.state() == 1; i++) d.update(16);
    int rolled = 0;
    bool was = false;
    for (int i = 0; i < 60 * 40; i++) { d.update(16); if (d.state() == 1 && !was) rolled++; was = d.state() == 1; }
    CHECK(rolled >= 2, "kein automatisches Rollen (%d)", rolled);
    d.render(f);
    CHECK(mean_lum(f) > 8, "Wuerfel zu dunkel");
  }
  // --- Himmel
  {
    CHECK(std::fabs(SkyScene::sun_height(12 * 3600.0f) - 1.0f) < 0.01f, "Mittag");
    CHECK(std::fabs(SkyScene::sun_height(0.0f) + 1.0f) < 0.01f, "Mitternacht");
    CHECK(std::fabs(SkyScene::sun_height(6 * 3600.0f)) < 0.01f && std::fabs(SkyScene::sun_height(18 * 3600.0f)) < 0.01f, "Auf-/Untergang");
    float z1[3], h1[3], z2[3], h2[3];
    SkyScene::sky_colors(1.0f, z1, h1);
    SkyScene::sky_colors(-1.0f, z2, h2);
    CHECK(z1[2] > z2[2] * 4 && h1[0] > h2[0] * 4, "Tag/Nacht-Farben");
    SkyScene s(pi_layout::blocks, 4, false);
    Inputs in;
    double lum[4];
    const float hours[4] = {0.0f, 6.0f, 12.0f, 18.2f};
    for (int k = 0; k < 4; k++) {
      in.clock_s = hours[k] * 3600.0f;
      s.set_inputs(in);
      for (int i = 0; i < 80; i++) s.update(16);
      s.render(f);
      lum[k] = mean_lum(f);
    }
    printf("Himmel Helligkeit 0h/6h/12h/18h: %.1f %.1f %.1f %.1f\n", lum[0], lum[1], lum[2], lum[3]);
    CHECK(lum[2] > lum[0] * 6, "Mittag nicht viel heller als Nacht (%.1f / %.1f)", lum[2], lum[0]);
    CHECK(lum[2] > lum[1], "Mittag dunkler als Daemmerung");
    CHECK(lum[0] > 0.5, "Nacht ganz schwarz (Sterne fehlen)");
    // Wetter: Niederschlag und Nebel
    SkyScene w(pi_layout::blocks, 4, true);
    in.clock_s = 14 * 3600.0f;
    bool drops_ok = true;
    for (int sc = 0; sc < 6; sc++) {
      in.weather = sc;
      for (int i = 0; i < 400; i++) {
        // Kippen: Schwerkraft wandert, Tropfen muessen auf der Haut bleiben
        const float a = i * 0.02f;
        in.down[0] = -0.6f * std::cos(a); in.down[1] = -0.6f * std::sin(a); in.down[2] = -0.5f;
        w.set_inputs(in);
        w.update(16);
        for (int k = 0; k < w.n_drops_; k++) {
          const SkyScene::Drop &d = w.drop_[k];
          const int n = d.face % 3;
          if (std::fabs(std::fabs(d.p[n]) - 1.0f) > 0.02f || d.face < 0 || d.face > 5) drops_ok = false;
          for (int c = 0; c < 3; c++) if (std::fabs(d.p[c]) > 1.0001f) drops_ok = false;
        }
      }
      const int expect = (sc == 2 || sc == 4) ? SkyScene::kDrops : (sc == 3 ? SkyScene::kFlakes : 0);
      CHECK(w.n_drops_ == expect, "Szene %d: %d Tropfen statt %d", sc, w.n_drops_, expect);
      w.render(f);
      CHECK(mean_lum(f) > 5, "Szene %d zu dunkel", sc);
      if (sc == 5) CHECK(stddev(f) < 45, "Nebel zu kontrastreich (%.1f)", stddev(f));
      if (sc == 0) CHECK(stddev(f) > 20, "Sonne ohne Kontrast (%.1f)", stddev(f));
    }
    CHECK(drops_ok, "Tropfen verlassen die Haut");
  }
  printf(fails ? "test_scenes: %d Fehler\n" : "test_scenes ok\n", fails);
  return fails ? 1 : 0;
}
