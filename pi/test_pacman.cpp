// Test: Pac-Man laeuft bergab, frisst Punkte, Geister fangen ihn, Kraftpille, Level-Wechsel, Anzeige.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "anim.h"
#include "pacman.h"
#include "pad.h"
#include "pi_layout.h"
#include "registry.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

namespace cube {
struct PacmanTest {
  static void set_pellets_left(Pacman &p, int n) { p.pellets_left_ = n; }
  static std::vector<uint8_t> &pel(Pacman &p) { return p.pel_; }
  static void eat(Pacman &p) { p.eat(); }
  static void put(Pacman &p, Pacman::Ent &e, int cell) {
    e.cell = cell;
    e.face = cell >> 12;
    p.skin_.cell_pos(cell, e.p);
  }
};
}  // namespace cube
using cube::Pacman;
using cube::PacmanTest;

static float height(const float p[3], const float down[3]) { return p[0] * down[0] + p[1] * down[1] + p[2] * down[2]; }
static bool consistent(const Pacman &g) {
  return g.skin_.cell_of(g.pac_.p, g.pac_.face) == g.pac_.cell && (g.pac_.cell >> 12) == g.pac_.face;
}
static cube::Inputs pad(int dx, int dy) {  // Controller verbunden, Richtung gehalten (0, 0 = keine)
  cube::Inputs i;
  i.pad_on = true; i.pad_dx = dx; i.pad_dy = dy;
  return i;
}
static void run(Pacman &g, const cube::Inputs &in, float seconds) {
  const int n = (int)(seconds * 62.5f);
  for (int i = 0; i < n; i++) { g.set_inputs(in); g.update(16); }
}

int main() {
  Pacman g(pi_layout::blocks, 7);
  CHECK(g.face_mask() == 7 && g.pellets_left() == 3 * Pacman::kPelletsPerFace && g.pellets_left() == 507);
  CHECK(g.power_left() == 3 && g.pellets_total() == 507 && g.power_total() == 3);
  int counted = 0, power = 0;
  for (int c = 0; c < cube::SkinGeo::CELLS; c++) {
    counted += g.pellet_at(c) != 0; power += g.pellet_at(c) == 2;
    if (g.pellet_at(c)) CHECK((c >> 12) < 3);  // Punkte nur auf den drei Spielflaechen
  }
  CHECK(counted == 507 && power == 3);
  CHECK(g.state_ == Pacman::Ready && g.lives_ == 3 && g.score_ == 0);
  CHECK(consistent(g));

  // ---- Controller "unten" (Fallrichtung der Flaeche): Pac-Man wird tiefer (Ruhelage, Wuerfel auf der Ecke) und frisst Punkte (die Geister sind noch weit weg)
  cube::Inputs in = pad(0, 1);
  const float rest[3] = {-0.57735027f, -0.57735027f, -0.57735027f};
  const float h0 = height(g.pac_.p, rest);
  run(g, in, 2.2f);  // Ready
  CHECK(g.state_ == Pacman::Play);
  for (int i = 0; i < 6 * 62; i++) { run(g, in, 1.0f / 62.5f); CHECK(consistent(g)); }
  const float h1 = height(g.pac_.p, rest);
  printf("Hoehe (Richtung nach unten) %.2f -> %.2f, Punkte %d, uebrig %d\n", h0, h1, g.score_, g.pellets_left());
  CHECK(h1 > h0 + 0.5f);
  CHECK(g.score_ >= 50 && g.pellets_left() < 507);
  CHECK(g.allowed(g.pac_.cell));  // am Rand angekommen: Wand, nicht weiter

  // ---- Controller "oben": er laeuft wieder hoch
  cube::Inputs in2 = pad(0, -1);
  const float a0 = height(g.pac_.p, rest);
  run(g, in2, 5.0f);
  const float a1 = height(g.pac_.p, rest);
  printf("Nach \"oben\": Hoehe %.2f -> %.2f\n", a0, a1);
  CHECK(a1 < a0 - 0.5f);
  CHECK(consistent(g));

  // ---- Waagerechte Flaeche (Schwerkraft senkrecht zur Flaeche): er bleibt stehen
  {
    Pacman p(pi_layout::blocks, 3);
    cube::Inputs flat = pad(0, 0);   // Controller da, aber keine Richtung: Pac-Man steht
    run(p, flat, 2.0f);
    const int c0 = p.pac_.cell;
    run(p, flat, 3.0f);
    CHECK(p.pac_.cell == c0 && !p.moving_);
    // Geister kommen und fangen ihn: nach hoechstens 60 s ist ein Leben weg
    int min_lives = 3;
    for (int i = 0; i < 62 * 60; i++) { p.set_inputs(flat); p.update(16); min_lives = std::min(min_lives, p.lives_); }
    printf("Leben nach 60 s Stillstand: %d (Punkte %d)\n", min_lives, p.score_);
    CHECK(min_lives < 3);
    // Weiter bis zum Spielende und neuem Spiel
    bool over = false, again = false;
    for (int i = 0; i < 62 * 240; i++) {
      p.set_inputs(flat); p.update(16);
      if (p.state_ == Pacman::GameOver) over = true;
      if (over && p.state_ == Pacman::Ready && p.lives_ == 3 && p.score_ == 0) { again = true; break; }
    }
    CHECK(over && again);
  }

  // ---- Kraftpille, Geist fressen, Augen laufen zurueck ins Haus
  {
    Pacman p(pi_layout::blocks, 5);
    cube::Inputs flat = pad(0, 0);
    run(p, flat, 2.2f);
    PacmanTest::put(p, p.pac_, Pacman::cell_index(0, 32, 32));
    PacmanTest::eat(p);
    CHECK(p.power_left() == 2 && p.scared_t_ > 7.0f && p.score_ >= 50);
    for (auto &gh : p.ghost_) gh.mode = Pacman::Scared;
    PacmanTest::put(p, p.ghost_[0].e, p.pac_.cell);
    const int s0 = p.score_;
    p.set_inputs(flat);
    p.update(16);
    CHECK(p.score_ == s0 + 200 && p.ghost_[0].mode == Pacman::Eyes && p.state_ == Pacman::Play);
    bool home = false;
    for (int i = 0; i < 62 * 15; i++) {
      p.set_inputs(flat); p.update(16);
      if (p.ghost_[0].mode == Pacman::House || p.ghost_[0].mode == Pacman::Hunt) { home = true; break; }
    }
    CHECK(home);
    // Pille wirkt nur eine Weile
    run(p, flat, 9.0f);
    CHECK(p.scared_t_ == 0);
    for (auto &gh : p.ghost_) CHECK(gh.mode != Pacman::Scared);
  }

  // ---- Alle Punkte gefressen: Stufe 2, neue Punkte
  {
    Pacman p(pi_layout::blocks, 9);
    cube::Inputs flat = pad(0, 0);
    run(p, flat, 2.2f);
    std::fill(PacmanTest::pel(p).begin(), PacmanTest::pel(p).end(), 0);
    PacmanTest::set_pellets_left(p, 0);
    p.set_inputs(flat); p.update(16);
    CHECK(p.state_ == Pacman::Won);
    run(p, flat, 2.5f);
    CHECK(p.level_ == 2 && p.pellets_left() == 507 && p.state_ == Pacman::Ready && p.lives_ == 3);
  }

  // ---- Anzeige: Pac-Man gelb, Punkte, Geister sichtbar; Registry
  {
    Pacman p(pi_layout::blocks, 7);
    cube::Inputs flat = pad(0, 0);
    run(p, flat, 2.2f);
    cube::Frame f;
    p.render(f);
    int yellow = 0, lit = 0, white = 0;
    const uint8_t *d = f.data();
    for (int i = 0; i < cube::W * cube::H; i++) {
      const uint8_t *q = d + 3 * i;
      if (q[0] || q[1] || q[2]) lit++;
      if (q[0] == 255 && q[1] == 220 && q[2] == 0) yellow++;
      if (q[0] == 255 && q[1] == 255 && q[2] == 255) white++;
    }
    printf("Anzeige: %d Pixel leuchten, %d gelb (Pac-Man), %d weiss (Geisteraugen)\n", lit, yellow, white);
    CHECK(lit > 300 && lit < 1500);
    CHECK(yellow >= 12 && yellow <= 25);
    CHECK(white >= 4);
    auto a = cube::make_by_name("pacman", pi_layout::blocks);
    CHECK(a && std::string(a->name()) == "Pac-Man");
  }

  // ---- Steuerung: alle acht Richtungen am Controller laufen so, wie die Flaeche aufrecht gesehen wird (oben = oben), auch schraeg als Treppe
  {
    double sum = 0, worst = 0;
    int n = 0;
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dy) continue;
        for (int face : {0, 1, 2}) {
          Pacman p(pi_layout::blocks, 7, 63);
          cube::Inputs w = pad(0, 0);
          run(p, w, 2.2f);
          PacmanTest::put(p, p.pac_, Pacman::cell_index(face, 32, 32));
          p.pac_.h[0] = p.pac_.h[1] = p.pac_.h[2] = 0;
          p.pac_.h[(face + 1) % 3] = 1.0f;   // Richtung achsenparallel in der Ebene der Flaeche
          const float p0[3] = {p.pac_.p[0], p.pac_.p[1], p.pac_.p[2]};
          w = pad(dx, dy);
          for (int i = 0; i < 40; i++) { p.set_inputs(w); p.update(16); }
          float d[3] = {p.pac_.p[0] - p0[0], p.pac_.p[1] - p0[1], p.pac_.p[2] - p0[2]}, want[3];
          CHECK(cube::pad_heading(face, dx, dy, want));
          const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
          if (!(l > 0.1f)) printf("  keine Bewegung bei Richtung %d %d, Flaeche %d\n", dx, dy, face);
          CHECK(l > 0.1f);
          const double ang = std::acos(std::max(-1.0f, std::min(1.0f, (d[0] * want[0] + d[1] * want[1] + d[2] * want[2]) / std::max(l, 1e-6f)))) * 180.0 / 3.14159265;
          sum += ang; n++; worst = std::max(worst, ang);
        }
      }
    printf("Steuerung: mittlerer Richtungsfehler %.1f Grad, groesster %.1f (8 Richtungen, 3 Flaechen)\n", sum / n, worst);
    CHECK(sum / n < 8.0 && worst < 20.0);
  }

  // ---- Ohne Controller spielt der Autopilot: frisst Punkte, bleibt im Spielfeld, verliert ab und zu ein Leben
  for (int mask : {7, 63}) {
    Pacman p(pi_layout::blocks, 21, mask);
    cube::Inputs none;   // pad_on = false
    bool bad = false;
    int moved = 0, last = p.pac_.cell, eaten_max = 0, deaths = 0, prev_lives = p.lives_;
    for (int i = 0; i < 62 * 120; i++) {
      p.set_inputs(none);
      p.update(16);
      if (!p.allowed(p.pac_.cell) || !consistent(p)) bad = true;
      if (p.pac_.cell != last) { moved++; last = p.pac_.cell; }
      eaten_max = std::max(eaten_max, p.pellets_total() - p.pellets_left());
      if (p.lives_ < prev_lives) deaths++;
      prev_lives = p.lives_;
    }
    printf("Autopilot Feld %2d: %d Zellen gelaufen, bis zu %d Punkte gefressen, %d Leben verloren, Punktestand %d\n", mask, moved, eaten_max, deaths, p.score_);
    CHECK(!bad);
    CHECK(moved > 500 && p.score_ > 400);
  }

  // ---- Waende: nie ausserhalb des Spielfelds, auch bei wildem Kippen; alle Spielfeld-Varianten
  for (int mask : {7, 56, 63}) {
    Pacman p(pi_layout::blocks, 11, mask);
    int faces = 0;
    for (int f = 0; f < 6; f++) faces += (mask >> f) & 1;
    CHECK(p.pellets_total() == faces * 169 && p.power_total() == faces);
    CHECK(p.allowed(p.pac_.cell));
    uint32_t r = 12345;
    cube::Inputs w = pad(0, 1);
    bool bad = false;
    int moved = 0, last = p.pac_.cell;
    for (int i = 0; i < 62 * 240; i++) {
      if (i % 200 == 0) {  // alle ca. 3 s eine neue Richtung am Controller
        r = r * 1664525u + 1013904223u;
        w = pad((int)((r >> 8) % 3) - 1, (int)((r >> 16) % 3) - 1);
      }
      p.set_inputs(w);
      p.update(16);
      if (!p.allowed(p.pac_.cell) || !consistent(p)) bad = true;
      for (auto &gh : p.ghost_) if (!p.allowed(gh.e.cell)) bad = true;
      if (p.pac_.cell != last) { moved++; last = p.pac_.cell; }
    }
    printf("Spielfeld %2d: %d Flaechen, Pac-Man hat %d Zellen gewechselt, Punkte %d, Leben %d\n", mask, faces, moved, p.score_, p.lives_);
    CHECK(!bad);
    CHECK(moved > 150);
    // Erreichbarkeit: alle Zellen des Spielfelds haben eine endliche Entfernung (Haut des Spielfelds ist zusammenhaengend)
    p.set_inputs(w);
    for (int c = 0; c < cube::SkinGeo::CELLS; c += 53) if (p.allowed(c) && p.dist_to_pac(c) < 0 && p.state_ == Pacman::Play) CHECK(false);
  }
  {
    auto a = cube::make_by_name("pacmanunten", pi_layout::blocks);
    auto b = cube::make_by_name("pacman6", pi_layout::blocks);
    CHECK(a && b);
  }

  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Pac-Man in Ordnung\n");
  return 0;
}
