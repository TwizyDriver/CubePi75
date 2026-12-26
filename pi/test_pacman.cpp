// Test: Pac-Man wie im Original auf einer Flaeche (Labyrinth, Punkte, Geister, Kraftpille, Tunnel, Leben, Level, Autopilot, Darstellung).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "anim.h"
#include "pacman.h"
#include "pad.h"
#include "pi_layout.h"
#include "registry.h"

using cube::Pacman;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FEHLER Zeile %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static cube::Inputs pad(int dx, int dy) {
  cube::Inputs i;
  i.pad_on = true; i.pad_dx = dx; i.pad_dy = dy;
  return i;
}
static void run(Pacman &g, const cube::Inputs &in, float seconds) {
  const int n = (int)(seconds * 62.5f);
  for (int i = 0; i < n; i++) { g.set_inputs(in); g.update(16); }
}
static void to_play(Pacman &g) {
  cube::Inputs none;
  run(g, none, 2.4f);
  g.set_inputs(none);
}
static bool in_wall(const Pacman::Ent &e) { return Pacman::wall((int)std::floor(e.x), (int)std::floor(e.y)); }

int main() {
  // ---- Labyrinth
  int dots = 0, power = 0, px = -1, py = -1;
  bool sym = true, doors = true;
  for (int y = 0; y < Pacman::kH; y++) {
    CHECK((int)std::strlen(Pacman::kMaze[y]) == Pacman::kW, "Zeile %d hat falsche Laenge", y);
    for (int x = 0; x < Pacman::kW; x++) {
      const char c = Pacman::kMaze[y][x];
      dots += c == '.'; power += c == 'o';
      if (c == 'P') { px = x; py = y; }
      if (c != Pacman::kMaze[y][Pacman::kW - 1 - x]) sym = false;
      if (c == '-' && !(Pacman::wall(x - 1, y) && Pacman::wall(x + 1, y))) doors = false;
    }
  }
  CHECK(sym, "Labyrinth nicht symmetrisch");
  CHECK(doors, "Tuer nicht zwischen zwei Waenden");
  CHECK(dots == 172 && power == 4, "Punkte %d / Kraftpillen %d", dots, power);
  CHECK(px == 9 && py == 15, "Startfeld");
  {  // alle Punkte erreichbar (Tuer zu)
    static int d[Pacman::kH][Pacman::kW];
    for (auto &r : d) for (int &v : r) v = -1;
    int qx[400], qy[400], h = 0, t = 0;
    d[py][px] = 0; qx[t] = px; qy[t++] = py;
    while (h < t) {
      const int x = qx[h], y = qy[h++];
      const int dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};
      for (int k = 0; k < 4; k++) {
        int nx = x + dx[k], ny = y + dy[k];
        if (ny == 9) nx = (nx + Pacman::kW) % Pacman::kW;
        if (Pacman::wall(nx, ny) || Pacman::door(nx, ny) || d[ny][nx] >= 0) continue;
        d[ny][nx] = 1; qx[t] = nx; qy[t++] = ny;
      }
    }
    bool all = true;
    for (int y = 0; y < Pacman::kH; y++) for (int x = 0; x < Pacman::kW; x++) if ((Pacman::kMaze[y][x] == '.' || Pacman::kMaze[y][x] == 'o') && d[y][x] < 0) all = false;
    CHECK(all, "nicht alle Punkte erreichbar");
  }

  // ---- Start
  Pacman g(pi_layout::blocks, 7);
  CHECK(g.state() == Pacman::Ready && g.lives() == 3 && g.score() == 0 && g.level() == 1 && g.face() == 0, "Startzustand");
  CHECK(g.dots_left() == 176, "Punkte am Start %d", g.dots_left());
  CHECK(g.ghost_[0].mode == Pacman::Roam && g.ghost_[1].mode == Pacman::House, "Geister am Start");
  CHECK(std::strcmp(g.name(), "Pac-Man") == 0, "Name");

  // ---- Steuerung: nach rechts, Punkte fressen, Wand stoppt
  to_play(g);
  CHECK(g.state() == Pacman::Play, "Spiel laeuft nach READY");
  g.pac_.x = 9.5f; g.pac_.y = 15.5f; g.pac_.dir = 2; g.pac_.dtx = g.pac_.dty = -1;
  run(g, pad(1, 0), 0.5f);
  CHECK(g.pac_.x > 11.5f && g.pac_.dir == 0 && std::fabs(g.pac_.y - 15.5f) < 1e-3f, "Pac-Man laeuft nach rechts (x=%.2f)", g.pac_.x);
  CHECK(g.score() >= 20 && g.dots_left() <= 173, "Punkte gefressen (%d)", g.score());
  run(g, pad(1, 0), 0.9f);
  CHECK(g.pac_.x < 15.0f && !in_wall(g.pac_), "Wand haelt an (x=%.2f)", g.pac_.x);

  // ---- Abbiegen mit Merken: nach oben gedrueckt, bevor die Kreuzung da ist
  {
    Pacman a(pi_layout::blocks, 3);
    to_play(a);
    a.pac_.x = 5.5f; a.pac_.y = 15.5f; a.pac_.dir = 2;      // laeuft nach links auf Zeile 15; bei x=4.5 gibt es eine Abzweigung nach oben? (Zeile 14 Spalte 4 ist Punkt)
    run(a, pad(0, -1), 0.4f);
    CHECK(a.pac_.dir == 3 && a.pac_.y < 15.0f, "Abbiegen nach oben (y=%.2f dir=%d)", a.pac_.y, a.pac_.dir);
    run(a, pad(1, 0), 0.05f);   // Umkehren-Test: links/rechts je nach Lage, mindestens keine Wand
    CHECK(!in_wall(a.pac_), "nicht in der Wand");
  }
  // ---- Umkehren jederzeit
  {
    Pacman a(pi_layout::blocks, 3);
    to_play(a);
    a.pac_.x = 6.2f; a.pac_.dir = 2;
    run(a, pad(1, 0), 0.1f);
    CHECK(a.pac_.dir == 0 && a.pac_.x > 6.2f, "Umkehren mitten auf dem Weg");
  }

  // ---- Tunnel
  {
    Pacman a(pi_layout::blocks, 3);
    to_play(a);
    for (auto &gh : a.ghost_) { gh.mode = Pacman::House; gh.wait = 100; gh.e.y = 9.5f; }
    a.pac_.x = 1.5f; a.pac_.y = 9.5f; a.pac_.dir = 2;
    run(a, pad(-1, 0), 0.6f);
    CHECK(a.pac_.x > 14.0f && !in_wall(a.pac_), "Tunnel bringt Pac-Man auf die andere Seite (x=%.2f)", a.pac_.x);
  }

  // ---- Kraftpille, Geist fressen, Augen, zurueck ins Spiel
  {
    Pacman a(pi_layout::blocks, 5);
    to_play(a);
    a.eat_power();
    CHECK(a.fright_t_ > 1.0f && a.ghost_[0].scared, "Kraftpille macht Geister aengstlich");
    a.fright_t_ = 60.0f;
    const int s0 = a.score();
    a.ghost_[0].mode = Pacman::Roam;
    a.ghost_[0].e.x = a.pac_.x; a.ghost_[0].e.y = a.pac_.y;
    run(a, cube::Inputs(), 0.05f);
    CHECK(a.ghost_[0].mode == Pacman::Eyes && a.score() >= s0 + 200 && a.ghosts_eaten_ >= 1, "Geist gefressen (+200)");
    bool back = false;
    for (int i = 0; i < 20 * 62 && !back; i++) { a.update(16); if (a.ghost_[0].mode == Pacman::Roam || a.ghost_[0].mode == Pacman::Leaving) back = true; if (in_wall(a.ghost_[0].e)) { CHECK(false, "Augen in der Wand"); break; } }
    CHECK(back && !a.ghost_[0].scared, "Augen finden nach Hause");
  }

  // ---- Zusammenstoss, Leben, Game over, neues Spiel
  {
    Pacman a(pi_layout::blocks, 5);
    to_play(a);
    a.ghost_[0].mode = Pacman::Roam; a.ghost_[0].scared = false;
    a.ghost_[0].e.x = a.pac_.x; a.ghost_[0].e.y = a.pac_.y;
    run(a, cube::Inputs(), 0.03f);
    CHECK(a.state() == Pacman::Dying && a.deaths_ == 1, "Zusammenstoss");
    run(a, cube::Inputs(), 2.0f);
    CHECK(a.lives() == 2 && a.state() == Pacman::Ready, "Leben verloren (%d)", a.lives());
    CHECK(std::fabs(a.pac_.x - 9.5f) < 1e-3f && std::fabs(a.pac_.y - 15.5f) < 1e-3f, "Pac-Man wieder am Start");
    to_play(a);
    a.lives_ = 1;
    a.ghost_[0].mode = Pacman::Roam; a.ghost_[0].scared = false;
    a.ghost_[0].e.x = a.pac_.x; a.ghost_[0].e.y = a.pac_.y;
    run(a, cube::Inputs(), 0.03f);
    run(a, cube::Inputs(), 2.0f);
    CHECK(a.state() == Pacman::GameOver && a.lives() == 0, "Game over");
    run(a, cube::Inputs(), 3.5f);
    CHECK(a.games_ == 1 && a.lives() == 3 && a.score() == 0 && a.level() == 1 && a.dots_left() == 176, "neues Spiel");
  }

  // ---- Letzter Punkt: naechstes Level
  {
    Pacman a(pi_layout::blocks, 5);
    to_play(a);
    for (auto &r : a.dot_) for (auto &c : r) c = 0;
    a.dot_[15][8] = 1; a.dots_left_ = 1;
    run(a, pad(-1, 0), 0.6f);
    CHECK(a.state() == Pacman::Won, "Level geschafft");
    run(a, cube::Inputs(), 3.0f);
    CHECK(a.level() == 2 && a.dots_left() == 176 && (a.state() == Pacman::Ready || a.state() == Pacman::Play), "Level 2 mit neuen Punkten (Level %d)", a.level());
  }

  // ---- L/R: Spiel auf andere Flaeche
  {
    Pacman a(pi_layout::blocks, 5);
    cube::Inputs i = pad(0, 0);
    i.pad_press = cube::kPadR; a.set_inputs(i); a.update(16);
    CHECK(a.face() == 1, "R: naechste Flaeche");
    i.pad_press = cube::kPadL; a.set_inputs(i); a.update(16);
    i.pad_press = cube::kPadL; a.set_inputs(i); a.update(16);
    CHECK(a.face() == 5, "L: vorige Flaeche");
  }

  // ---- Autopilot: lange Laufzeit, immer in erlaubten Kacheln, frisst fleissig
  {
    Pacman a(pi_layout::blocks, 11);
    bool ok = true;
    int best = 0, eaten_max = 0;
    cube::Inputs none;
    for (int i = 0; i < 62 * 300 && ok; i++) {
      a.set_inputs(none); a.update(16);
      if (in_wall(a.pac_)) { ok = false; printf("Pac in Wand bei %.2f %.2f\n", a.pac_.x, a.pac_.y); }
      for (auto &gh : a.ghost_) if (in_wall(gh.e)) { ok = false; printf("Geist in Wand bei %.2f %.2f Modus %d\n", gh.e.x, gh.e.y, gh.mode); }
      if (a.score() > best) best = a.score();
      if (a.dots_eaten_ > eaten_max) eaten_max = a.dots_eaten_;
    }
    CHECK(ok, "Autopilot/Geister bleiben im Labyrinth");
    CHECK(best >= 600 && eaten_max >= 50, "Autopilot frisst (Punkte %d, gefressen %d)", best, eaten_max);
    printf("Autopilot 300 s: Punkte max %d, Level %d, Tode %d, Spiele %d, Geister gefressen %d\n", best, a.level(), a.deaths_, a.games_, a.ghosts_eaten_);
  }

  // ---- Darstellung: nur die gewaehlte Flaeche leuchtet, Waende/Punkte/Figuren sichtbar
  {
    Pacman a(pi_layout::blocks, 5);
    to_play(a);
    cube::Frame f;
    a.render(f);
    const uint8_t *r = f.raw();
    long lit[6] = {0, 0, 0, 0, 0, 0};
    long blue = 0, yellow = 0;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 384; x++) {
        const uint8_t *p = r + (y * 384 + x) * 3;
        if (p[0] + p[1] + p[2] > 30) { lit[x / 64]++; }
        if (p[2] > 200 && p[0] < 90) blue++;
        if (p[0] > 200 && p[1] > 200 && p[2] < 60) yellow++;
      }
    long others = 0;
    int fc = -1;
    long mx = 0;
    for (int k = 0; k < 6; k++) if (lit[k] > mx) { mx = lit[k]; fc = k; }
    for (int k = 0; k < 6; k++) if (k != fc) others += lit[k];
    CHECK(mx > 300 && others == 0, "nur eine Flaeche leuchtet (%ld, andere %ld)", mx, others);
    CHECK(blue > 80 && yellow >= 3, "Waende (%ld) und Pac-Man (%ld) sichtbar", blue, yellow);
  }

  // ---- Registry: ein Pac-Man, die alten Namen laufen weiter
  {
    cube::CubeLayout l = pi_layout::blocks;
    CHECK(cube::make_by_name("pacman", l) != nullptr, "pacman");
    CHECK(cube::make_by_name("pacmanunten", l) != nullptr, "alter Name pacmanunten");
    CHECK(cube::make_by_name("pacman6", l) != nullptr, "alter Name pacman6");
    CHECK(cube::is_game_name("pacman"), "pacman ist ein Spiel");
  }

  if (fails == 0) printf("Pac-Man in Ordnung\n");
  return fails ? 1 : 0;
}
