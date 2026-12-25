// Test: Pac-Man laeuft bergab, frisst Punkte, Geister fangen ihn, Kraftpille, Level-Wechsel, Anzeige.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "anim.h"
#include "pacman.h"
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

  // ---- Bergab laufen bei Ruhelage (Wuerfel auf der Ecke): Pac-Man wird tiefer und frisst Punkte (die Geister sind noch weit weg)
  cube::Inputs in;
  const float rest[3] = {in.down[0], in.down[1], in.down[2]};
  const float h0 = height(g.pac_.p, rest);
  run(g, in, 2.2f);  // Ready
  CHECK(g.state_ == Pacman::Play);
  for (int i = 0; i < 6 * 62; i++) { run(g, in, 1.0f / 62.5f); CHECK(consistent(g)); }
  const float h1 = height(g.pac_.p, rest);
  printf("Hoehe (Richtung nach unten) %.2f -> %.2f, Punkte %d, uebrig %d\n", h0, h1, g.score_, g.pellets_left());
  CHECK(h1 > h0 + 0.5f);
  CHECK(g.score_ >= 50 && g.pellets_left() < 507);
  CHECK(g.allowed(g.pac_.cell));  // am Rand angekommen: Wand, nicht weiter

  // ---- Wuerfel gekippt: er laeuft in die neue Richtung bergab
  cube::Inputs in2;
  const float inv = 0.57735027f;
  in2.down[0] = inv; in2.down[1] = inv; in2.down[2] = inv;
  const float a0 = height(g.pac_.p, in2.down);
  run(g, in2, 5.0f);
  const float a1 = height(g.pac_.p, in2.down);
  printf("Nach dem Kippen: Hoehe %.2f -> %.2f\n", a0, a1);
  CHECK(a1 > a0 + 0.5f);
  CHECK(consistent(g));

  // ---- Waagerechte Flaeche (Schwerkraft senkrecht zur Flaeche): er bleibt stehen
  {
    Pacman p(pi_layout::blocks, 3);
    cube::Inputs flat;
    flat.down[0] = -1; flat.down[1] = 0; flat.down[2] = 0;  // Flaeche 0 hat die Normale +x: Gewicht druckt auf diese Flaeche
    flat.down[0] = 1;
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
    cube::Inputs flat;
    flat.down[0] = 1; flat.down[1] = 0; flat.down[2] = 0;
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
    cube::Inputs flat;
    flat.down[0] = 1;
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
    cube::Inputs flat;
    flat.down[0] = 1;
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

  // ---- Steuerung folgt der Neigungsrichtung in jedem Winkel (nicht nur in vier Achsrichtungen), auch mit Sensorrauschen
  {
    double sum = 0, worst = 0, worst_noise = 0;
    int n = 0;
    for (int noisy = 0; noisy < 2; noisy++)
      for (int th = 0; th < 360; th += 15) {
        Pacman p(pi_layout::blocks, 7, 63);
        cube::Inputs w;
        const float a = (float)th * 3.14159265f / 180.0f, m = 0.5f;
        const float base[3] = {-std::sqrt(1 - m * m), m * std::cos(a), m * std::sin(a)};
        for (int i = 0; i < 3; i++) w.down[i] = base[i];
        run(p, w, 2.2f);
        PacmanTest::put(p, p.pac_, Pacman::cell_index(0, 32, 32));
        const float p0[3] = {p.pac_.p[0], p.pac_.p[1], p.pac_.p[2]};
        uint32_t r = 99 + th;
        for (int i = 0; i < 62; i++) {
          if (noisy) {  // Rauschen: Richtung wackelt um bis zu ca. 3 Grad
            for (int k2 = 0; k2 < 3; k2++) { r = r * 1664525u + 1013904223u; w.down[k2] = base[k2] + (((r >> 9) & 255) / 127.5f - 1.0f) * 0.05f; }
          }
          p.set_inputs(w);
          p.update(16);
        }
        const double ang = std::atan2(p.pac_.p[2] - p0[2], p.pac_.p[1] - p0[1]) * 180.0 / 3.14159265;
        const double e = std::fabs(std::fmod(ang - th + 540.0, 360.0) - 180.0);
        if (!noisy) { sum += e; n++; worst = std::max(worst, e); }
        else worst_noise = std::max(worst_noise, e);
      }
    printf("Steuerung: mittlerer Richtungsfehler %.1f Grad, groesster %.1f (ohne Rauschen), %.1f (mit Rauschen)\n", sum / n, worst, worst_noise);
    CHECK(sum / n < 5.0 && worst < 8.0 && worst_noise < 12.0);
  }

  // ---- Waende: nie ausserhalb des Spielfelds, auch bei wildem Kippen; alle Spielfeld-Varianten
  for (int mask : {7, 56, 63}) {
    Pacman p(pi_layout::blocks, 11, mask);
    int faces = 0;
    for (int f = 0; f < 6; f++) faces += (mask >> f) & 1;
    CHECK(p.pellets_total() == faces * 169 && p.power_total() == faces);
    CHECK(p.allowed(p.pac_.cell));
    uint32_t r = 12345;
    cube::Inputs w;
    bool bad = false;
    int moved = 0, last = p.pac_.cell;
    for (int i = 0; i < 62 * 240; i++) {
      if (i % 200 == 0) {  // alle ca. 3 s eine neue Kipprichtung
        r = r * 1664525u + 1013904223u;
        float v[3] = {((r >> 4) & 255) / 127.5f - 1.0f, ((r >> 12) & 255) / 127.5f - 1.0f, ((r >> 20) & 255) / 127.5f - 1.0f};
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) + 1e-3f;
        for (int k = 0; k < 3; k++) w.down[k] = v[k] / l;
      }
      p.set_inputs(w);
      p.update(16);
      if (!p.allowed(p.pac_.cell) || !consistent(p)) bad = true;
      for (auto &gh : p.ghost_) if (!p.allowed(gh.e.cell)) bad = true;
      if (p.pac_.cell != last) { moved++; last = p.pac_.cell; }
    }
    printf("Spielfeld %2d: %d Flaechen, Pac-Man hat %d Zellen gewechselt, Punkte %d, Leben %d\n", mask, faces, moved, p.score_, p.lives_);
    CHECK(!bad);
    CHECK(moved > 200);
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
