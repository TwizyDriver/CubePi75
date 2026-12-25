// Test: die zehn weiteren Musik-Animationen (musicfx.h): erzeugbar, ohne Ton lebendig und nicht leer, mit Ton heller, jede mit ihrer
// eigenen Eigenschaft (Schockwelle laeuft nach unten, Fluessigkeit folgt dem Lagesensor, Feuerwerk zuendet bei jedem Schlag, ...), Zeit je Bild.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

#include "anim.h"
#include "pi_layout.h"
#include "registry.h"
#include "musicfx.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static const char *const kNames[] = {"musikschock", "musikfall", "musikfluessig", "musikwarp", "musikmandala", "musikfeuerwerk", "musikbass", "musikplasma", "musikleben", "musikwelle"};

static PanelMap g_pm[6];

static void run(Animation &a, Inputs &in, float seconds, Frame &f) {
  const int n = (int)(seconds * 1000.0f / 16.0f);
  for (int i = 0; i < n; i++) { a.set_inputs(in); a.update(16); a.render(f); }
}
static int lit(Frame &f, int face, int thr) {
  int n = 0;
  const PanelMap &m = g_pm[face];
  for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) {
    const uint8_t *p = f.raw() + m.base + v * m.dv + u * m.du;
    if (p[0] > thr || p[1] > thr || p[2] > thr) n++;
  }
  return n;
}
static int lit_all(Frame &f, int thr) { int n = 0; for (int i = 0; i < 6; i++) n += lit(f, i, thr); return n; }
static long sum_all(Frame &f) {
  long s = 0;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = g_pm[fc];
    for (int v = 0; v < 64; v++) for (int u = 0; u < 64; u++) {
      const uint8_t *p = f.raw() + m.base + v * m.dv + u * m.du;
      s += p[0] + p[1] + p[2];
    }
  }
  return s;
}
static const uint8_t *px(Frame &f, int face, int u, int v) {
  const PanelMap &m = g_pm[face];
  return f.raw() + m.base + v * m.dv + u * m.du;
}
// Helligkeit an der obersten / untersten Ecke (Flaeche 0..2 oben: Ecke bei der Pixelposition mit kleinstem u+v, unten mit groesstem)
static int corner_top(Frame &f) { int s = 0; for (int fc = 0; fc < 3; fc++) { const uint8_t *p = px(f, fc, 1, 1); s += p[0] + p[1] + p[2]; } return s; }
static int corner_bottom(Frame &f) { int s = 0; for (int fc = 3; fc < 6; fc++) { const uint8_t *p = px(f, fc, 62, 62); s += p[0] + p[1] + p[2]; } return s; }

static void loud(Inputs &in, float lvl) {
  for (int b = 0; b < 16; b++) in.bands[b] = lvl * (1.0f - 0.04f * b);
  in.level = lvl;
}

int main() {
  make_panel_maps(pi_layout::blocks, g_pm);

  // alle zehn erzeugbar, Name gesetzt
  for (const char *n : kNames) {
    auto a = make_by_name(n, pi_layout::blocks);
    CHECK(a != nullptr);
    if (a) CHECK(a->name() != nullptr && a->name()[0] != 0);
  }
  CHECK(dynamic_cast<MusicShock *>(make_by_name("musikschock", pi_layout::blocks).get()) != nullptr);
  CHECK(dynamic_cast<MusicScope *>(make_by_name("musikwelle", pi_layout::blocks).get()) != nullptr);

  // Ohne Ton: jede Animation zeigt etwas (nicht leer, nicht ueberall hell) und stuerzt nicht; mit Ton ist es im Mittel heller oder bunter
  for (const char *n : kNames) {
    auto a = make_by_name(n, pi_layout::blocks);
    Frame f;
    Inputs in;
    run(*a, in, 4.0f, f);
    const int quiet_lit = lit_all(f, 25);
    const long quiet_sum = sum_all(f);
    Inputs lo;
    loud(lo, 0.7f);
    uint32_t beat = 1;
    for (int i = 0; i < 250; i++) {
      if (i % 28 == 0) lo.beat_id = ++beat;
      a->set_inputs(lo); a->update(16); a->render(f);
    }
    const int loud_lit = lit_all(f, 25);
    const long loud_sum = sum_all(f);
    printf("%-15s %-16s Stille: %5d helle Pixel (Summe %ld)   laut: %5d (Summe %ld)\n", n, a->name(), quiet_lit, quiet_sum, loud_lit, loud_sum);
    CHECK(quiet_lit > 0 || std::strcmp(n, "musikfeuerwerk") == 0);   // das Feuerwerk darf kurz dunkel sein, zuendet aber nach dem Leerlauf
    if (std::strcmp(n, "musikplasma") != 0) CHECK(quiet_lit < 6 * 64 * 64 * 9 / 10);   // das Plasma fuellt die ganze Haut
    CHECK(loud_lit > 0);
  }

  // Schockwelle: ein Schlag startet eine Welle an der obersten Ecke, sie laeuft nach unten (oben zuerst hell, dann unten) und verschwindet
  {
    MusicShock a(pi_layout::blocks);
    Inputs in;
    Frame f;
    run(a, in, 0.3f, f);
    CHECK(a.active() == 0);
    in.beat_id = 5;
    in.level = 0.6f;
    a.set_inputs(in); a.update(16); a.render(f);
    CHECK(a.active() == 1);
    const float p0 = a.w_[0].pos;
    int top_max = 0, bot_max = 0, t_top = 0, t_bot = 0;
    for (int i = 0; i < 200; i++) {
      a.set_inputs(in); a.update(16); a.render(f);
      const int tp = corner_top(f), bt = corner_bottom(f);
      if (tp > top_max) { top_max = tp; t_top = i; }
      if (bt > bot_max) { bot_max = bt; t_bot = i; }
    }
    printf("Schockwelle: oben max %d (Bild %d), unten max %d (Bild %d), Pos %.2f -> %.2f\n", top_max, t_top, bot_max, t_bot, p0, a.w_[0].pos);
    CHECK(t_top < t_bot);                 // oben zuerst, unten spaeter
    CHECK(a.w_[0].pos < p0 - 0.2f || a.active() == 0);
    run(a, in, 3.0f, f);
    CHECK(a.active() == 0);
    // Ohne Ton und ohne Schlag kommt von selbst eine sanfte Welle
    Inputs q;
    MusicShock b(pi_layout::blocks);
    int seen = 0;
    for (int i = 0; i < 400; i++) { b.set_inputs(q); b.update(16); b.render(f); seen = std::max(seen, b.active()); }
    CHECK(seen >= 1);
  }

  // Wasserfall: Bass im Eingang landet in der neuesten Zeile, danach fliesst es nach unten
  {
    MusicFall a(pi_layout::blocks);
    Inputs in;
    Frame f;
    run(a, in, 0.5f, f);
    Inputs lo;
    loud(lo, 0.9f);
    for (int b = 4; b < 16; b++) lo.bands[b] = 0;
    run(a, lo, 0.3f, f);
    int newest = 0;
    float mx = 0;
    for (int r = 0; r < MusicFall::kRows; r++) if (a.hist_[r][0] > mx) { mx = a.hist_[r][0]; newest = r; }
    CHECK(mx > 0.5f);
    CHECK(a.hist_[newest][12] < 0.2f);
    run(a, in, 1.0f, f);
    printf("Wasserfall: Bass-Spitze %.2f, helle Pixel nach 1 s Stille %d\n", mx, lit_all(f, 25));
    CHECK(lit_all(f, 25) > 0);       // die Spur ist noch sichtbar
    run(a, in, 4.0f, f);
    CHECK(lit_all(f, 150) < 100);    // nach 4 s Stille sind die hellen Teile herausgeflossen, nur das schwache Leerlaufmuster bleibt
  }

  // Fluessigkeit: unten gefuellt bei normaler Lage, oben gefuellt, wenn der Wuerfel auf dem Kopf steht
  {
    MusicLiquid a(pi_layout::blocks);
    Inputs in;
    Frame f;
    run(a, in, 3.0f, f);
    const int top_n = corner_top(f), bot_n = corner_bottom(f);
    printf("Fluessigkeit normal: oben %d unten %d Pegel %.2f\n", top_n, bot_n, a.level());
    CHECK(bot_n > 100);
    CHECK(top_n < bot_n);
    in.down[0] = in.down[1] = in.down[2] = 0.57735027f;   // auf den Kopf gestellt
    run(a, in, 3.0f, f);
    const int top_f = corner_top(f), bot_f = corner_bottom(f);
    printf("Fluessigkeit gedreht: oben %d unten %d\n", top_f, bot_f);
    CHECK(top_f > 100);
    CHECK(bot_f < top_f);
    CHECK(a.gravity()[0] > 0.5f);
    // Mehr Pegel = mehr Fluessigkeit
    MusicLiquid b(pi_layout::blocks), c(pi_layout::blocks);
    Inputs q, lo;
    loud(lo, 0.9f);
    run(b, q, 3.0f, f);
    const int nq = lit_all(f, 25);
    run(c, lo, 3.0f, f);
    const int nl = lit_all(f, 25);
    printf("Fluessigkeit: leise %d, laut %d\n", nq, nl);
    CHECK(nl > nq);
  }

  // Sternenflug: der Bass macht schneller
  {
    MusicWarp a(pi_layout::blocks), b(pi_layout::blocks);
    Inputs q, lo;
    Frame f;
    loud(lo, 0.9f);
    for (int i = 4; i < 16; i++) lo.bands[i] = 0.1f;
    run(a, q, 2.0f, f);
    run(b, lo, 2.0f, f);
    printf("Sternenflug: Tempo leise %.2f, laut %.2f\n", a.speed(), b.speed());
    CHECK(b.speed() > a.speed() * 2.0f);
  }

  // Mandala: die Blaetter folgen den Baendern (Bass = Blattmitte lang, Hoehen = Luecke)
  {
    MusicMandala a(pi_layout::blocks);
    Inputs in;
    Frame f;
    run(a, in, 1.0f, f);
    const float q0 = a.petal(0.0f), q1 = a.petal(1.0f);
    Inputs lo;
    for (int b = 0; b < 4; b++) lo.bands[b] = 0.9f;
    lo.level = 0.5f;
    run(a, lo, 1.0f, f);
    printf("Mandala: Blatt Mitte %.2f -> %.2f, Luecke %.2f -> %.2f\n", q0, a.petal(0.0f), q1, a.petal(1.0f));
    CHECK(a.petal(0.0f) > q0 + 0.3f);
    CHECK(a.petal(1.0f) < a.petal(0.0f) - 0.3f);
  }

  // Feuerwerk: jeder Schlag zuendet eine Kugel; nach ihrer Lebensdauer ist alles wieder dunkel
  {
    MusicBurst a(pi_layout::blocks);
    Inputs in;
    in.level = 0.5f;   // kein Leerlauf-Feuerwerk
    Frame f;
    run(a, in, 0.3f, f);
    CHECK(a.active() == 0);
    CHECK(lit_all(f, 10) == 0);
    in.beat_id = 3;
    a.set_inputs(in); a.update(16);
    CHECK(a.active() >= 1);
    run(a, in, 0.6f, f);
    const int n1 = lit_all(f, 25);
    printf("Feuerwerk: nach 0.6 s %d helle Pixel\n", n1);
    CHECK(n1 > 40);
    run(a, in, 3.0f, f);
    CHECK(a.active() == 0);
    CHECK(lit_all(f, 10) == 0);
  }

  // Bassdrum: die Membran waechst mit dem Bass
  {
    MusicBass a(pi_layout::blocks), b(pi_layout::blocks);
    Inputs q, lo;
    Frame f;
    loud(lo, 0.9f);
    run(a, q, 1.0f, f);
    run(b, lo, 1.0f, f);
    printf("Bassdrum: Membran leise %.1f, laut %.1f Pixel\n", a.cone(), b.cone());
    CHECK(b.cone() > a.cone() + 8.0f);
    // auf jeder Flaeche gleich viel (nur andere Farbe)
    CHECK(lit(f, 0, 25) > 300);
    CHECK(lit(f, 0, 25) == lit(f, 3, 25));
  }

  // Plasma: laut ist heller als leise
  {
    MusicPlasma a(pi_layout::blocks), b(pi_layout::blocks);
    Inputs q, lo;
    Frame f;
    loud(lo, 0.9f);
    run(a, q, 2.0f, f);
    const long s0 = sum_all(f);
    run(b, lo, 2.0f, f);
    const long s1 = sum_all(f);
    printf("Plasma: Summe leise %ld, laut %ld\n", s0, s1);
    CHECK(s1 > s0 * 12 / 10);
  }

  // Lebensspiel: lebt, ein Schlag saet eine Kolonie dazu
  {
    MusicLife a(pi_layout::blocks);
    Inputs in;
    in.level = 0.2f;
    Frame f;
    run(a, in, 1.0f, f);
    CHECK(a.population() > 0);
    CHECK(a.generations() > 2);
    for (int i = 0; i < MusicLife::CELLS; i++) { a.alive_[i] = 0; a.age_[i] = 0; }
    const int before = a.population();
    a.seed_at(100, 0.3f, 100);
    const int after = a.population();
    printf("Leben: Kolonie %d -> %d Zellen, %d Generationen\n", before, after, a.generations());
    CHECK(after > before + 5);
    run(a, in, 0.5f, f);
    CHECK(lit_all(f, 25) > 0);
  }

  // Oszilloskop: Auslenkung waechst mit dem Pegel, ohne Ton bleibt eine ruhige Linie
  {
    MusicScope a(pi_layout::blocks), b(pi_layout::blocks);
    Inputs q, lo;
    Frame f;
    loud(lo, 0.9f);
    run(a, q, 1.0f, f);
    run(b, lo, 1.0f, f);
    float ma = 0, mb = 0;
    for (float x = -45; x <= 45; x += 1.0f) { ma = std::fmax(ma, std::fabs(a.wave_at(x))); mb = std::fmax(mb, std::fabs(b.wave_at(x))); }
    printf("Oszilloskop: Auslenkung leise %.1f, laut %.1f Pixel\n", ma, mb);
    CHECK(ma > 0.5f && ma < 8.0f);
    CHECK(mb > ma * 2.0f);
    CHECK(lit_all(f, 25) > 100);
    // auf allen Flaechen dasselbe Bild
    CHECK(lit(f, 0, 25) == lit(f, 4, 25));
  }

  // Zeit je Bild (update + render), Vergleich mit der bestehenden Musik-Anzeige
  {
    printf("Zeit je Bild:\n");
    const char *all[] = {"musik", "musikkreis", "musikschock", "musikfall", "musikfluessig", "musikwarp", "musikmandala", "musikfeuerwerk", "musikbass", "musikplasma", "musikleben", "musikwelle"};
    for (const char *n : all) {
      auto a = make_by_name(n, pi_layout::blocks);
      Inputs lo;
      loud(lo, 0.7f);
      Frame f;
      uint32_t beat = 1;
      for (int i = 0; i < 60; i++) { if (i % 15 == 0) lo.beat_id = ++beat; a->set_inputs(lo); a->update(16); a->render(f); }
      const auto t0 = std::chrono::steady_clock::now();
      const int N = 200;
      for (int i = 0; i < N; i++) { if (i % 15 == 0) lo.beat_id = ++beat; a->set_inputs(lo); a->update(16); a->render(f); }
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / N;
      printf("  %-15s %.3f ms\n", n, ms);
      CHECK(ms < 4.0);
    }
  }

  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Musik-Animationen in Ordnung\n");
  return 0;
}
