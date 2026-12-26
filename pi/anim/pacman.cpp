#include "pacman.h"
#include "pad.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cube {

namespace {

constexpr float kPitch = SkinGeo::kPitch;

// Genau eine Zelle weiter und auf der Zellmitte einrasten (Richtung achsenparallel), wie bei Tron
void step_cell(const SkinGeo &sk, float p[3], float h[3], int &face) {
  move_on_skin(sk, p, h, face, kPitch);
  int c = sk.cell_of(p, face);
  sk.cell_pos(c, p);
  face = c >> 12;
  for (int i = 0; i < 3; i++) h[i] = std::round(h[i]);
  h[face % 3] = 0;
}

void turn90(const float h[3], int face, int dir, float out[3]) {
  float o[3];
  SkinGeo::rotate(h, face, 0.0f, (float)dir, o);
  for (int i = 0; i < 3; i++) out[i] = std::round(o[i]);
}

float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float dist2(const float a[3], const float b[3]) {
  float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
  return x * x + y * y + z * z;
}

const uint8_t kGhostRgb[4][3] = {{255, 0, 0}, {255, 120, 190}, {0, 230, 230}, {255, 140, 0}};

}  // namespace

Pacman::Pacman(const CubeLayout &layout, uint32_t seed, int face_mask) {
  mask_ = face_mask & 63;
  if (!mask_) mask_ = 7;
  rng_ = seed * 2654435761U + 1980U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  pel_.assign(SkinGeo::CELLS, 0);
  pac_dist_.assign(SkinGeo::CELLS, -1);
  pel_dist_.assign(SkinGeo::CELLS, -1);
  home_dist_.assign(SkinGeo::CELLS, -1);
  queue_.assign(SkinGeo::CELLS, 0);
  allowed_.assign(SkinGeo::CELLS, 0);
  for (int c = 0; c < SkinGeo::CELLS; c++) allowed_[c] = (mask_ >> (c >> 12)) & 1;
  // Startflaeche: die erste des Spielfelds; Geisterhaus: die gegenueberliegende, sonst die letzte andere
  start_face_ = 0;
  while (!((mask_ >> start_face_) & 1)) start_face_++;
  house_face_ = -1;
  if (start_face_ + 3 < 6 && ((mask_ >> (start_face_ + 3)) & 1)) house_face_ = start_face_ + 3;
  else for (int f = 5; f >= 0; f--) if (f != start_face_ && ((mask_ >> f) & 1)) { house_face_ = f; break; }
  if (house_face_ < 0) house_face_ = start_face_;
  // Punkteraster: Zellen (u, v) mit u % 5 == 2 und v % 5 == 2 auf jeder Flaeche; Kraftpille in der Mitte (32, 32) jeder Flaeche
  for (int f = 0; f < 6; f++) {
    if (!((mask_ >> f) & 1)) continue;
    for (int v = kSpacing / 2; v < FACE; v += kSpacing)
      for (int u = kSpacing / 2; u < FACE; u += kSpacing) {
        const int c = cell_index(f, u, v);
        pel_list_.push_back((uint16_t)c);
        float p[3];
        skin_.cell_pos(c, p);
        pel_pos_.insert(pel_pos_.end(), p, p + 3);
      }
  }
  home_ = cell_index(house_face_, 32, 32);
  bfs(home_, home_dist_);
  new_game();
}

void Pacman::bfs(int src, std::vector<int16_t> &d) {
  std::fill(d.begin(), d.end(), (int16_t)-1);
  size_t head = 0, tail = 0;
  d[src] = 0;
  queue_[tail++] = (uint16_t)src;
  while (head < tail) {
    const int c = queue_[head++];
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++)
      if (d[nb[k]] < 0 && allowed_[nb[k]]) {
        d[nb[k]] = (int16_t)(d[c] + 1);
        queue_[tail++] = (uint16_t)nb[k];
      }
  }
}

void Pacman::refill() {
  std::fill(pel_.begin(), pel_.end(), 0);
  pellets_left_ = 0;
  power_left_ = 0;
  pellets_total_ = (int)pel_list_.size();
  power_total_ = 0;
  for (uint16_t c : pel_list_) {
    const int u = c & 63, v = (c >> 6) & 63;
    const bool power = u == 32 && v == 32;
    pel_[c] = power ? 2 : 1;
    pellets_left_++;
    if (power) { power_left_++; power_total_++; }
  }
}

void Pacman::reset_positions() {
  auto put = [&](Ent &e, int face, int u, int v) {
    e.face = face;
    e.cell = cell_index(face, u, v);
    skin_.cell_pos(e.cell, e.p);
    for (int i = 0; i < 3; i++) e.h[i] = skin_.g[face].ru[i] / kPitch;
    for (int i = 0; i < 3; i++) e.h[i] = std::round(e.h[i]);
    e.h[face % 3] = 0;
  };
  put(pac_, start_face_, 27, 27);  // neben der Kraftpille in der Mitte der ersten Flaeche
  for (int i = 0; i < kGhosts; i++) {
    Ghost &g = ghost_[i];
    put(g.e, house_face_, 30 + (i & 1) * 4, 30 + (i >> 1) * 4);  // "Geisterhaus": Mitte einer anderen Flaeche
    g.mode = House;
    g.acc = 0;
    g.wait = 1.5f + 2.5f * (float)i;
  }
  scared_t_ = 0;
  combo_ = 0;
  pac_acc_ = 0;
  moving_ = false;
  for (int i = 0; i < 3; i++) err_[i] = 0;
  pac_dist_cell_ = -1;
}

void Pacman::new_game() {
  score_ = 0;
  lives_ = 3;
  level_ = 1;
  refill();
  reset_positions();
  state_ = Ready;
  timer_ = 2.0f;
}

Pacman::Ent Pacman::step_from(const Ent &e, const float h[3]) const {
  Ent t = e;
  for (int i = 0; i < 3; i++) t.h[i] = h[i];
  step_cell(skin_, t.p, t.h, t.face);
  t.cell = skin_.cell_of(t.p, t.face);
  return t;
}

// Spielt Pac-Man ohne Controller selbst: geht zur naechsten Pille (Breitensuche von allen Pillen aus) und weicht jagenden Geistern aus,
// jagt blaue Geister, solange die Kraftpille wirkt. Liefert die Richtung (Achsenvektor in der Flaechenebene).
bool Pacman::autopilot(float out[3]) {
  if (pellets_left_ <= 0) return false;
  std::fill(pel_dist_.begin(), pel_dist_.end(), (int16_t)-1);
  size_t head = 0, tail = 0;
  for (uint16_t c : pel_list_)
    if (pel_[c]) { pel_dist_[c] = 0; queue_[tail++] = c; }
  while (head < tail) {
    const int c = queue_[head++];
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++)
      if (pel_dist_[nb[k]] < 0 && allowed_[nb[k]]) {
        pel_dist_[nb[k]] = (int16_t)(pel_dist_[c] + 1);
        queue_[tail++] = (uint16_t)nb[k];
      }
  }
  float c[4][3];
  for (int i = 0; i < 3; i++) c[0][i] = pac_.h[i];
  turn90(pac_.h, pac_.face, -1, c[1]);
  turn90(pac_.h, pac_.face, +1, c[2]);
  for (int i = 0; i < 3; i++) c[3][i] = -pac_.h[i];
  int best = -1;
  float bs = 1e9f;
  for (int i = 0; i < 4; i++) {
    const Ent nx = step_from(pac_, c[i]);
    if (!allowed_[nx.cell]) continue;
    float sc = pel_dist_[nx.cell] < 0 ? 999.0f : (float)pel_dist_[nx.cell];
    if (i == 3) sc += 2.5f;   // nicht hin und her laufen
    for (const Ghost &g : ghost_) {
      if (g.mode == House || g.mode == Eyes) continue;
      const int gd = pac_dist_[g.e.cell];
      if (gd < 0 || gd > 14) continue;
      float d[3] = {g.e.p[0] - pac_.p[0], g.e.p[1] - pac_.p[1], g.e.p[2] - pac_.p[2]};
      const float l = std::sqrt(dot3(d, d));
      if (l < 1e-6f) continue;
      const float toward = dot3(c[i], d) / l;
      if (g.mode == Hunt && gd < 12 && toward > 0.3f) sc += (12.0f - (float)gd) * toward * 3.0f;
      else if (g.mode == Scared && scared_t_ > 2.0f && gd < 10) sc -= (10.0f - (float)gd) * toward * 1.5f;
    }
    if (sc < bs) { bs = sc; best = i; }
  }
  if (best < 0) return false;
  for (int i = 0; i < 3; i++) out[i] = c[best][i];
  return true;
}

void Pacman::pac_tick() {
  // Richtung: Controller (nur solange eine Richtung gehalten wird) oder, ohne Controller, der Autopilot. Der Lagesensor steuert Pac-Man nicht mehr.
  float t[3];
  const bool have = in_.pad_on ? pad_heading(pac_.face, in_.pad_dx, in_.pad_dy, t) : autopilot(t);
  moving_ = false;
  if (!have) {  // keine Richtung gehalten: stehen bleiben
    for (int i = 0; i < 3; i++) err_[i] = 0;
    return;
  }
  const float m = 1.0f;
  // Beliebige Neigungsrichtung statt nur vier Achsen: Fehlerverteilung. Der Sollvektor (Laenge 1) wird in jedem Schritt auf err_ addiert,
  // gelaufen wird in die Achsenrichtung, die am besten zu err_ passt, und der gelaufene Schritt wird wieder abgezogen. Im Mittel laeuft er
  // so genau in Neigungsrichtung (auch diagonal als Treppe), ohne dass eine Richtung an den Grenzen zwischen zwei Achsen hin- und herspringt.
  for (int i = 0; i < 3; i++) err_[i] += t[i] / m;
  SkinGeo::tangent(err_, pac_.face, err_);  // nach einer Kante liegt err_ evtl. nicht mehr in der Flaechenebene
  float el = std::sqrt(dot3(err_, err_));
  if (el > 1.6f) for (int i = 0; i < 3; i++) err_[i] *= 1.6f / el;
  float c[4][3];
  for (int i = 0; i < 3; i++) c[0][i] = pac_.h[i];
  turn90(pac_.h, pac_.face, -1, c[1]);
  turn90(pac_.h, pac_.face, +1, c[2]);
  for (int i = 0; i < 3; i++) c[3][i] = -pac_.h[i];
  Ent nx[4];
  int best = -1;
  float bd = 0;
  for (int i = 0; i < 4; i++) {
    nx[i] = step_from(pac_, c[i]);
    if (!allowed_[nx[i].cell]) continue;  // Wand: er rutscht am Rand entlang
    const float d = dot3(c[i], err_);
    if (best < 0 || d > bd) { best = i; bd = d; }
  }
  if (best < 0 || bd < 0.3f) return;  // nur Wand in Gefaelle-Richtung: stehen bleiben (err_ waechst bis ein Schritt am Rand lohnt)
  for (int i = 0; i < 3; i++) err_[i] -= c[best][i];
  pac_ = nx[best];
  for (int i = 0; i < 3; i++) pac_.h[i] = std::round(pac_.h[i]);
  moving_ = true;
  eat();
}

void Pacman::eat() {
  const float r2 = (2.3f * kPitch) * (2.3f * kPitch);
  for (size_t i = 0; i < pel_list_.size(); i++) {
    const int c = pel_list_[i];
    if (!pel_[c]) continue;
    if (dist2(&pel_pos_[3 * i], pac_.p) > r2) continue;
    if (pel_[c] == 2) {
      score_ += 50;
      power_left_--;
      scared_t_ = kScaredTime;
      combo_ = 0;
      for (Ghost &g : ghost_)
        if (g.mode == Hunt) g.mode = Scared;
    } else {
      score_ += 10;
    }
    pel_[c] = 0;
    pellets_left_--;
  }
}

void Pacman::ghost_tick(int gi) {
  Ghost &g = ghost_[gi];
  float c[3][3];
  for (int i = 0; i < 3; i++) c[0][i] = g.e.h[i];
  turn90(g.e.h, g.e.face, -1, c[1]);
  turn90(g.e.h, g.e.face, +1, c[2]);
  Ent t[3];
  float score[3];
  for (int k = 0; k < 3; k++) {
    t[k] = step_from(g.e, c[k]);
    if (!allowed_[t[k].cell]) { score[k] = 1e9f; continue; }  // Wand
    float s;
    if (g.mode == Eyes) s = (float)home_dist_[t[k].cell];
    else if (g.mode == Scared) s = -(float)pac_dist_[t[k].cell];
    else s = (float)pac_dist_[t[k].cell];
    // nicht auf die Zelle eines anderen Geistes laufen, sonst liegen alle vier uebereinander
    if (g.mode != Eyes)
      for (int j = 0; j < kGhosts; j++)
        if (j != gi && ghost_[j].mode != Eyes && ghost_[j].mode != House && ghost_[j].e.cell == t[k].cell) s += 3.0f;
    s += rnd() * 0.8f;  // Gleichstand zufaellig aufloesen
    score[k] = s;
  }
  int pick = 0;
  for (int k = 1; k < 3; k++)
    if (score[k] < score[pick]) pick = k;
  if (score[pick] >= 1e9f) {  // Sackgasse: umkehren
    float back[3] = {-g.e.h[0], -g.e.h[1], -g.e.h[2]};
    g.e = step_from(g.e, back);
    for (int i = 0; i < 3; i++) g.e.h[i] = std::round(g.e.h[i]);
    if (!allowed_[g.e.cell]) { g.e = step_from(g.e, g.e.h); }  // sollte nicht vorkommen
    return;
  }
  // Eigenarten: der zweite biegt manchmal zufaellig ab, der dritte oft, der vierte gibt auf, wenn er nah dran ist
  const float noise[4] = {0.0f, 0.10f, 0.30f, 0.0f};
  if (g.mode == Hunt && rnd() < noise[gi]) {
    const int r = (int)(rbits() % 3);
    if (score[r] < 1e9f) pick = r;
  }
  if (g.mode == Hunt && gi == 3 && pac_dist_[g.e.cell] >= 0 && pac_dist_[g.e.cell] < 14) {
    for (int k = 0; k < 3; k++) score[k] = allowed_[t[k].cell] ? -(float)pac_dist_[t[k].cell] + rnd() * 0.8f : 1e9f;  // wegrennen
    pick = 0;
    for (int k = 1; k < 3; k++)
      if (score[k] < score[pick]) pick = k;
  }
  g.e = t[pick];
  for (int i = 0; i < 3; i++) g.e.h[i] = std::round(g.e.h[i]);
}

void Pacman::check_collisions() {
  const float r2 = (2.4f * kPitch) * (2.4f * kPitch);
  for (Ghost &g : ghost_) {
    if (g.mode == Eyes || g.mode == House) continue;
    if (dist2(g.e.p, pac_.p) > r2) continue;
    if (g.mode == Scared) {
      score_ += 200 << std::min(combo_, 3);
      combo_++;
      g.mode = Eyes;
    } else {
      state_ = Dying;
      timer_ = 1.4f;
      return;
    }
  }
}

void Pacman::play(float dt) {
  if (scared_t_ > 0) {
    scared_t_ -= dt;
    if (scared_t_ <= 0) {
      scared_t_ = 0;
      for (Ghost &g : ghost_)
        if (g.mode == Scared) g.mode = Hunt;
    }
  }
  // Pac-Man
  pac_acc_ += kPacSpeed * dt;
  int n = (int)pac_acc_;
  pac_acc_ -= (float)n;
  if (n > 3) n = 3;
  for (int i = 0; i < n; i++) pac_tick();
  if (pac_.cell != pac_dist_cell_) {
    bfs(pac_.cell, pac_dist_);
    pac_dist_cell_ = pac_.cell;
  }
  // Geister
  const float base = std::min(8.5f + 0.5f * (float)(level_ - 1), 11.5f);
  for (int gi = 0; gi < kGhosts; gi++) {
    Ghost &g = ghost_[gi];
    if (g.mode == House) {
      g.wait -= dt;
      if (g.wait <= 0) g.mode = scared_t_ > 0 ? Scared : Hunt;
      continue;
    }
    const float speed = g.mode == Eyes ? 22.0f : (g.mode == Scared ? 6.0f : base);
    g.acc += speed * dt;
    int k = (int)g.acc;
    g.acc -= (float)k;
    if (k > 4) k = 4;
    for (int i = 0; i < k; i++) {
      ghost_tick(gi);
      if (g.mode == Eyes && home_dist_[g.e.cell] <= 1) {
        g.mode = House;
        g.wait = 1.0f;
        break;
      }
    }
  }
  check_collisions();
  if (state_ == Play && pellets_left_ == 0) {
    state_ = Won;
    timer_ = 2.2f;
  }
}

void Pacman::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  update_up();
  switch (state_) {
    case Ready:
      timer_ -= dt;
      if (timer_ <= 0) state_ = Play;
      break;
    case Play:
      play(dt);
      break;
    case Dying:
      timer_ -= dt;
      if (timer_ <= 0) {
        lives_--;
        if (lives_ <= 0) {
          state_ = GameOver;
          timer_ = 3.5f;
        } else {
          reset_positions();
          state_ = Ready;
          timer_ = 1.6f;
        }
      }
      break;
    case GameOver:
      timer_ -= dt;
      if (timer_ <= 0) new_game();
      break;
    case Won:
      timer_ -= dt;
      if (timer_ <= 0) {
        level_++;
        refill();
        reset_positions();
        state_ = Ready;
        timer_ = 1.6f;
      }
      break;
  }
  std::snprintf(status_, sizeof status_, "Punkte %d, Leben %d, Stufe %d, Punkte uebrig %d", score_, lives_, level_, pellets_left_);
}

int Pacman::cell_off(int cell, int du, int dv) const {
  int nb[4];
  for (; du > 0; du--) { skin_.neighbors4(cell, nb); cell = nb[1]; }
  for (; du < 0; du++) { skin_.neighbors4(cell, nb); cell = nb[0]; }
  for (; dv > 0; dv--) { skin_.neighbors4(cell, nb); cell = nb[3]; }
  for (; dv < 0; dv++) { skin_.neighbors4(cell, nb); cell = nb[2]; }
  return cell;
}

// Blickrichtung in Flaechenkoordinaten (Pixel), (1,0) wenn unklar
void Pacman::sprite_dir(const Ent &e, float &hu, float &hv) const {
  const SkinGeo::Face &g = skin_.g[e.face];
  hu = dot3(e.h, g.ru) / kPitch;
  hv = dot3(e.h, g.rv) / kPitch;
  if (std::fabs(hu) + std::fabs(hv) < 0.5f) { hu = 1; hv = 0; }
}

void Pacman::render(Frame &f) {
  f.clear();
  uint8_t *out = f.raw();
  auto px = [&](int cell) -> uint8_t * {
    const int fc = cell >> 12, v = (cell >> 6) & 63, u = cell & 63;
    return out + pm_[fc].base + u * pm_[fc].du + v * pm_[fc].dv;
  };
  auto set = [&](int cell, int r, int g, int b) {
    if (!allowed_[cell]) return;  // ausserhalb des Spielfelds bleibt es dunkel
    uint8_t *p = px(cell);
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
  };

  // Punkte
  const bool blink = ((int)(t_ * 3.0f)) & 1;
  const bool flash = (state_ == Won || state_ == GameOver) && (((int)(t_ * 5.0f)) & 1);
  for (uint16_t c : pel_list_) {
    if (!pel_[c]) continue;
    if (state_ == Won) { flash ? set(c, 255, 255, 255) : set(c, 40, 80, 255); continue; }
    if (state_ == GameOver) { flash ? set(c, 255, 30, 30) : set(c, 80, 10, 10); continue; }
    if (pel_[c] == 1) {
      set(c, 150, 105, 85);
    } else {
      const int k = blink ? 255 : 150;
      for (int dv = -1; dv <= 1; dv++)
        for (int du = -1; du <= 1; du++) set(cell_off(c, du, dv), k, (int)(k * 0.72f), (int)(k * 0.68f));
    }
  }

  // Leben: kleine gelbe Quadrate an der Kante v = 0 jeder Spielflaeche
  if (state_ != GameOver)
    for (int fc = 0; fc < 6; fc++) {
      if (!((mask_ >> fc) & 1)) continue;
      for (int i = 0; i < lives_; i++)
        for (int dv = 0; dv < 2; dv++)
          for (int du = 0; du < 2; du++) set(cell_index(fc, 5 + 5 * i + du, dv), 255, 200, 0);
    }

  // Geister
  for (int gi = 0; gi < kGhosts; gi++) {
    const Ghost &g = ghost_[gi];
    if (state_ == Dying || state_ == GameOver) continue;
    float hu, hv;
    sprite_dir(g.e, hu, hv);
    const int pu = (int)std::lround(-hv), pv = (int)std::lround(hu);  // senkrecht zur Blickrichtung
    const int fu = (int)std::lround(hu), fv = (int)std::lround(hv);
    int r = kGhostRgb[gi][0], gr = kGhostRgb[gi][1], b = kGhostRgb[gi][2];
    if (g.mode == Scared) {
      const bool white = scared_t_ < 2.0f && (((int)(t_ * 5.0f)) & 1);
      r = white ? 255 : 20; gr = white ? 255 : 30; b = white ? 255 : 255;
    }
    if (g.mode != Eyes) {
      for (int dv = -2; dv <= 2; dv++)
        for (int du = -2; du <= 2; du++) {
          if (du * du + dv * dv > 6) continue;
          set(cell_off(g.e.cell, du, dv), r, gr, b);
        }
    }
    if (g.mode != Scared) {  // Augen
      for (int s = -1; s <= 1; s += 2) set(cell_off(g.e.cell, fu + s * pu, fv + s * pv), 255, 255, 255);
    }
  }

  // Pac-Man
  if (state_ == GameOver) return;
  if (state_ == Ready && !blink) return;
  float hu, hv;
  sprite_dir(pac_, hu, hv);
  const float hl = std::sqrt(hu * hu + hv * hv);
  hu /= hl; hv /= hl;
  float open;  // halber Oeffnungswinkel im Bogenmass
  float scale = 1.0f;
  if (state_ == Dying) {
    const float k = 1.0f - timer_ / 1.4f;  // 0..1
    open = 0.3f + k * 2.8f;
    scale = 1.0f - 0.4f * k;
  } else if (moving_ || state_ == Ready) {
    const float ph = std::fabs(std::fmod(t_ * 7.0f, 2.0f) - 1.0f);  // 0..1..0
    open = 0.08f + 0.7f * ph;
  } else {
    open = 0.35f;
  }
  const float cos_open = std::cos(open);
  const float rad2 = 6.0f * scale * scale;
  for (int dv = -2; dv <= 2; dv++)
    for (int du = -2; du <= 2; du++) {
      const float d2 = (float)(du * du + dv * dv);
      if (d2 > rad2) continue;
      if (d2 > 0 && (du * hu + dv * hv) / std::sqrt(d2) > cos_open) continue;  // Mund
      set(cell_off(pac_.cell, du, dv), 255, 220, 0);
    }
}

}  // namespace cube
