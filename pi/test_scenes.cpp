// Prueft Kantenlauf, Wuerfeln, Tageshimmel und Wetterszene (anim/scenes.*).
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>

#include "anim.h"
#include "pad.h"
#include "pi_layout.h"
#include "scenes.h"
#include "scenes2.h"
#include "arcade.h"
#include "hexagon.h"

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
    // Ohne Lagesensor: Schuetteln und Kippen aendern nichts
    for (int i = 0; i < 200; i++) d.update(16);
    in.shake = 1.0f; in.down[0] = 0; in.down[1] = 0; in.down[2] = -1;
    d.set_inputs(in);
    d.update(16);
    CHECK(d.state() == 0, "Schuetteln darf nicht mehr rollen");
    in.shake = 0;
    // Controller: Haupttaste wuerfelt (nach Abkuehlzeit), Steuerkreuz allein nicht
    in.pad_on = true; in.pad_held = kPadLeft; in.pad_press = kPadLeft;
    d.set_inputs(in);
    d.update(16);
    CHECK(d.state() == 0, "Steuerkreuz darf nicht wuerfeln");
    in.pad_held = 0; in.pad_press = kPadSouth;
    d.set_inputs(in);
    d.update(16);
    CHECK(d.state() == 1, "Haupttaste rollt nicht");
    in.pad_on = false; in.pad_press = 0;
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
  // --- Tetris/Pong mit Controller: eine Flaeche gehoert dem Spieler
  {
    const CubeLayout &L = pi_layout::blocks;
    Tetris t(L, 7);
    Inputs in;
    in.pad_on = true;
    t.set_inputs(in);
    t.update(16);
    CHECK(t.human_face() == 0, "Spielerflaeche startet nicht bei 0");
    in.pad_press = kPadR; t.set_inputs(in); t.update(16); in.pad_press = 0;
    CHECK(t.human_face() == 2, "R schaltet nicht weiter (Spielflaechen 0, 2, 4)");
    in.pad_press = kPadL; t.set_inputs(in); t.update(16); in.pad_press = 0;
    in.pad_press = kPadL; t.set_inputs(in); t.update(16); in.pad_press = 0;
    CHECK(t.human_face() == 4, "L schaltet nicht zurueck");
    in.pad_press = kPadR; t.set_inputs(in); t.update(16); in.pad_press = 0;
    CHECK(t.human_face() == 0, "Flaeche 0 erwartet");
    { Frame ff; t.render(ff); const uint8_t *q = ff.raw(); long lit1 = 0; for (int y = 0; y < 64; y++) for (int x = 64; x < 128; x++) { const uint8_t *px = q + (y * 384 + x) * 3; if (px[0] > 200 || px[2] > 200) lit1++; } CHECK(lit1 > 20, "Anzeigeflaeche 1 zeigt Level und Punkte nicht (%ld)", lit1); }
    // Stein erscheint, Links/Rechts schieben, Drehen, Sofort-Fall
    t.set_inputs(in);
    for (int i = 0; i < 5; i++) t.update(16);
    Tetris::Game &g = t.g_[0];
    CHECK(g.active, "Spielerstein fehlt");
    const int x0 = g.px, r0 = g.rot;
    in.pad_press = kPadLeft; in.pad_held = kPadLeft; t.set_inputs(in); t.update(16);
    in.pad_press = 0; in.pad_held = 0; t.set_inputs(in);
    CHECK(g.px == x0 - 1, "Links schiebt nicht (%d -> %d)", x0, g.px);
    in.pad_press = kPadRight; in.pad_held = kPadRight; t.set_inputs(in); t.update(16);
    in.pad_press = 0; in.pad_held = 0; t.set_inputs(in);
    CHECK(g.px == x0, "Rechts schiebt nicht");
    if (g.type != 3) {   // der Quadratstein dreht sich optisch nicht, die Zahl aendert sich aber trotzdem
      in.pad_press = kPadSouth; t.set_inputs(in); t.update(16); in.pad_press = 0; t.set_inputs(in);
      CHECK(g.rot == ((r0 + 1) & 3), "Haupttaste dreht nicht");
    }
    const int pieces = g.pieces;
    in.pad_press = kPadWest; t.set_inputs(in); t.update(16); in.pad_press = 0; t.set_inputs(in);
    CHECK(!g.active || g.pieces == pieces, "Sofort-Fall setzt den Stein nicht");
    int filled = 0;
    for (int y = 0; y < Tetris::kRows; y++) for (int x = 0; x < Tetris::kCols; x++) filled += g.b[y][x] != 0;
    CHECK(filled >= 4, "Stein nach Sofort-Fall nicht im Feld (%d)", filled);
    // ohne Eingabe faellt der Spielerstein langsam von selbst und bleibt gueltig; 40 s lang
    bool fit = true;
    for (int i = 0; i < 60 * 40; i++) {
      t.update(16);
      if (g.active && g.state == 0 && !Tetris::fits(g.b, g.type, g.rot, g.px, g.py)) fit = false;
    }
    CHECK(fit, "Spielerstein steckt in der Wand");
    // Punkte und Level: Tabelle, Level alle 10 Zeilen, Punkte kommen beim Zeilenloeschen dazu
    CHECK(Tetris::points_for(1, 1) == 40 && Tetris::points_for(4, 3) == 3600, "Punktetabelle");
    {
      Tetris::Game q;
      q.game_lines = 9; CHECK(Tetris::level(q) == 1, "Level 1 bei 9 Zeilen");
      q.game_lines = 10; CHECK(Tetris::level(q) == 2, "Level 2 bei 10 Zeilen");
      Tetris t2(L, 9);
      Inputs none;
      t2.set_inputs(none);
      for (int i = 0; i < 60 * 60; i++) t2.update(16);
      int pts = t2.total_score();
      CHECK(t2.total_lines() > 10 && (pts > 0 || t2.total_games() > 0), "Computerspieler sammelt Punkte (%d)", pts);
      bool lv_ok = true;
      for (const Tetris::Game &gg : t2.g_) if (gg.game_lines > gg.lines || gg.score < 0) lv_ok = false;
      CHECK(lv_ok, "Zeilenzaehler des laufenden Spiels groesser als Gesamtzahl");
    }
    // Controller weg: Computer uebernimmt die Flaeche wieder
    in.pad_on = false; t.set_inputs(in);
    const int lines0 = t.total_lines();
    for (int i = 0; i < 60 * 60; i++) t.update(16);
    CHECK(t.total_lines() > lines0, "Computer spielt nach Controller-Abzug nicht weiter");
    Frame f;
    in.pad_on = true; t.set_inputs(in); t.update(16); t.render(f);
    CHECK(mean_lum(f) > 3, "Tetris mit Controller zu dunkel");

    Pong p(L, 7);
    in = Inputs();
    in.pad_on = true; in.pad_dy = 1;
    p.set_inputs(p.human_face() == 0 ? in : in);
    for (int i = 0; i < 60; i++) p.update(16);
    CHECK(p.g_[0].pr > Pong::kHalfH - Pong::kPadHalf - 0.5f, "Pong: Schlaeger folgt 'unten' nicht (%.1f)", p.g_[0].pr);
    in.pad_dy = -1; p.set_inputs(in);
    for (int i = 0; i < 80; i++) p.update(16);
    CHECK(p.g_[0].pr < -Pong::kHalfH + Pong::kPadHalf + 0.5f, "Pong: Schlaeger folgt 'oben' nicht (%.1f)", p.g_[0].pr);
    in.pad_dy = 0; in.pad_press = kPadR; p.set_inputs(in); p.update(16);
    CHECK(p.human_face() == 1, "Pong: R wechselt Flaeche nicht");
    in.pad_press = 0; p.set_inputs(in);
    bool ok = true;
    for (int i = 0; i < 60 * 60; i++) {
      p.update(16);
      for (const Pong::Game &g2 : p.g_) if (std::fabs(g2.by) > Pong::kHalfH + 0.01f || std::fabs(g2.pr) > Pong::kHalfH) ok = false;
    }
    CHECK(ok, "Pong mit Controller: Werte ausserhalb");
    p.render(f);
    CHECK(mean_lum(f) > 3, "Pong mit Controller zu dunkel");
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
  // --- Kamin, Unterwasser, Fraktal
  {
    const CubeLayout &L = pi_layout::blocks;
    auto block_lum = [&](Frame &fr, const int blocks[3]) {
      double s = 0;
      for (int b = 0; b < 3; b++)
        for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
          const uint8_t *px = fr.raw() + (y * W + blocks[b] * 64 + x) * 3;
          s += px[0] + px[1] + px[2];
        }
      return s / (3 * 64 * 64 * 3);
    };
    Inputs in;
    // Kamin: Flammen unten, oben dunkel, Funken entstehen und bleiben auf den unteren Flaechen
    {
      Hearth h(L, 2);
      h.set_inputs(in);
      int max_sparks = 0;
      bool sp_ok = true;
      for (int i = 0; i < 600; i++) {
        h.update(16);
        max_sparks = std::max(max_sparks, h.active_sparks());
        for (const Hearth::Spark &sp : h.spark_) if (sp.on && (sp.face < 3 || sp.face > 5 || sp.u < -1 || sp.v < -1 || sp.u > 64 || sp.v > 64)) sp_ok = false;
      }
      h.render(f);
      const double up = block_lum(f, L.upper), lo = block_lum(f, L.lower);
      printf("Kamin: Helligkeit oben %.1f unten %.1f, bis zu %d Funken\n", up, lo, max_sparks);
      CHECK(lo > up * 2 && lo > 8, "Kamin: unten nicht heller als oben");
      CHECK(max_sparks > 0 && sp_ok, "Kamin: Funken fehlen oder verlassen die Flaeche");
    }
    // Unterwasser: oben heller als unten, Blasen und Quallen bleiben auf der Haut
    {
      Aquarium a(L, 2);
      bool skin_ok = true;
      for (int i = 0; i < 3000; i++) {
        const float t = i * 0.01f;
        in.down[0] = -0.5f - 0.3f * std::sin(t); in.down[1] = -0.5f + 0.3f * std::cos(t * 0.7f); in.down[2] = -0.6f;
        a.set_inputs(in);
        a.update(16);
        for (const Aquarium::Bubble &b : a.bub_) {
          if (std::fabs(std::fabs(b.p[b.face % 3]) - 1.0f) > 0.02f) skin_ok = false;
          for (int c = 0; c < 3; c++) if (std::fabs(b.p[c]) > 1.0001f) skin_ok = false;
        }
        for (const Aquarium::Jelly &j : a.jel_) {
          if (std::fabs(std::fabs(j.p[j.face % 3]) - 1.0f) > 0.02f) skin_ok = false;
          for (int c = 0; c < 3; c++) if (std::fabs(j.p[c]) > 1.0001f) skin_ok = false;
        }
      }
      CHECK(skin_ok, "Unterwasser: Blasen oder Quallen verlassen die Haut");
      in.down[0] = in.down[1] = in.down[2] = -0.57735027f;
      a.set_inputs(in);
      for (int i = 0; i < 20; i++) a.update(16);
      a.render(f);
      const double up = block_lum(f, L.upper), lo = block_lum(f, L.lower);
      printf("Unterwasser: Helligkeit oben %.1f unten %.1f\n", up, lo);
      CHECK(up > lo * 1.4, "Unterwasser: oben nicht heller als unten");
    }
    // Fraktal
    {
      JuliaSphere j(L, 2);
      j.set_inputs(in);
      const uint8_t *c = j.cells();
      double mean = 0, var = 0;
      const int n = JuliaSphere::CELLS * 3;
      for (int i = 0; i < n; i++) mean += c[i];
      mean /= n;
      for (int i = 0; i < n; i++) var += (c[i] - mean) * (c[i] - mean);
      const double sd = std::sqrt(var / n);
      CHECK(sd > 25, "Fraktal: kaum Struktur (%.1f)", sd);
      CHECK(std::fabs(std::hypot(j.c_re(), j.c_im()) - 0.7885f) < 2e-3f, "Fraktal: Parameter nicht auf dem Kreis");
      j.render(f);
      const double m0 = mean_lum(f);
      CHECK(m0 > 20, "Fraktal zu dunkel (%.1f)", m0);
      uint64_t h0 = 0, h1 = 0;
      for (int i = 0; i < 384 * 64 * 3; i += 7) h0 = h0 * 31 + f.raw()[i];
      for (int i = 0; i < 700; i++) j.update(16);
      j.render(f);
      for (int i = 0; i < 384 * 64 * 3; i += 7) h1 = h1 * 31 + f.raw()[i];
      CHECK(h0 != h1, "Fraktal bewegt sich nicht");
    }
  }
  // --- Tetris und Pong
  {
    const CubeLayout &L = pi_layout::blocks;
    Inputs in;
    {
      Tetris t(L, 3);
      t.set_inputs(in);
      bool inv_ok = true, fit_ok = true;
      // eine Flaeche wird mit Schachbrett fast voll gestellt: muss das Spiel beenden und neu starten
      for (int y = 2; y < Tetris::kRows; y++) for (int x = 0; x < Tetris::kCols; x++) t.g_[0].b[y][x] = ((x + y) & 1) ? 2 : 0;
      for (int i = 0; i < 60 * 120; i++) {
        t.update(16);
        if (i % 7 == 0)
          for (const Tetris::Game &g : t.g_) {
            for (int y = 0; y < Tetris::kRows; y++) {
              int n = 0;
              for (int x = 0; x < Tetris::kCols; x++) { if (g.b[y][x] > 7) inv_ok = false; if (g.b[y][x]) n++; }
              if (n == Tetris::kCols && g.state == 0) inv_ok = false;   // volle Zeile muss sofort verschwinden (nur beim Blinken erlaubt)
            }
            if (g.active && g.state == 0 && !Tetris::fits(g.b, g.type, g.rot, g.px, g.py)) fit_ok = false;
          }
      }
      printf("Tetris: %d Zeilen, %d Spiele beendet in 120 s (6 Flaechen)\n", t.total_lines(), t.total_games());
      CHECK(inv_ok, "Tetris: Spielfeld ungueltig");
      CHECK(fit_ok, "Tetris: aktiver Stein steckt in der Wand oder in anderen Steinen");
      CHECK(t.total_lines() >= 30, "Tetris: zu wenige Zeilen (%d)", t.total_lines());
      CHECK(t.g_[0].games >= 1, "Tetris: Spielende wird nicht erkannt");
      t.render(f);
      CHECK(mean_lum(f) > 3, "Tetris zu dunkel");
    }
    {
      Pong p(L, 3);
      p.set_inputs(in);
      bool ok = true;
      for (int i = 0; i < 60 * 120; i++) {
        p.update(16);
        for (const Pong::Game &g : p.g_) {
          if (std::fabs(g.by) > Pong::kHalfH + 0.01f || std::fabs(g.bx) > Pong::kHalfW + 1.5f) ok = false;
          if (std::fabs(g.pl) > Pong::kHalfH || std::fabs(g.pr) > Pong::kHalfH) ok = false;
          if (g.sl > 9 || g.sr > 9) ok = false;
        }
      }
      printf("Pong: %d Punkte, %d Treffer in 120 s (6 Flaechen)\n", p.total_points(), p.total_hits());
      CHECK(ok, "Pong: Ball oder Schlaeger ausserhalb");
      CHECK(p.total_points() >= 12, "Pong: zu wenige Punkte (%d)", p.total_points());
      CHECK(p.total_hits() >= 30, "Pong: zu wenige Treffer (%d)", p.total_hits());
      p.render(f);
      CHECK(mean_lum(f) > 3, "Pong zu dunkel");
    }
  }
  {  // Hexagon: Wabengeometrie, alle Flaechen leuchten, Bild aendert sich mit der Zeit
    Hexagon h(pi_layout::blocks, 3);
    bool geo = true;
    for (int i = 0; i < 400; i++) {
      const float x = -40.0f + 0.2f * i, y = 33.0f - 0.17f * i;
      int q, r;
      float cx, cy;
      Hexagon::cell_of(x, y, q, r, cx, cy);
      const float e = Hexagon::edge_dist(x - cx, y - cy);
      if (e < -0.01f || e > Hexagon::kR * 0.8660254f + 0.01f) geo = false;     // Punkt liegt in der gefundenen Wabe
      if (std::fabs(Hexagon::edge_dist(0, 0) - Hexagon::kR * 0.8660254f) > 1e-3f) geo = false;
    }
    CHECK(geo, "Hexagon: Wabengeometrie");
    Frame a, b;
    h.update(16); h.render(a);
    const uint8_t *q = a.raw();
    long lit[6] = {0, 0, 0, 0, 0, 0};
    for (int y = 0; y < 64; y++) for (int x = 0; x < 384; x++) { const uint8_t *px = q + (y * 384 + x) * 3; if (px[0] + px[1] + px[2] > 60) lit[x / 64]++; }
    for (int k = 0; k < 6; k++) CHECK(lit[k] > 800, "Hexagon: Flaeche %d zu dunkel (%ld)", k, lit[k]);
    for (int i = 0; i < 100; i++) h.update(16);
    h.render(b);
    CHECK(std::memcmp(a.raw(), b.raw(), 384 * 64 * 3) != 0, "Hexagon: Bild aendert sich nicht");
    h.reshuffle(3);
    h.render(b);
    CHECK(mean_lum(b) > 3, "Hexagon zu dunkel nach reshuffle");
  }
  printf(fails ? "test_scenes: %d Fehler\n" : "test_scenes ok\n", fails);
  return fails ? 1 : 0;
}
