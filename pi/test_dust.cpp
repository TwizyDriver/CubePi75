// Test: Sternenstaub (Figuren, Ablauf Staub -> Sammeln -> Halten -> Zerfallen, Schuetteln, Determinismus, Zeit je Bild).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "anim.h"
#include "dust.h"
#include "pi_layout.h"
#include "registry.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static void run(StarDust &a, const Inputs &in, float seconds) {
  Frame f;
  const int n = (int)(seconds * 1000.0f / 16.0f);
  for (int i = 0; i < n; i++) { a.set_inputs(in); a.update(16); a.render(f); }
}

int main() {
  {
    auto a = make_by_name("sternenstaub", pi_layout::blocks);
    CHECK(a != nullptr);
    CHECK(dynamic_cast<StarDust *>(a.get()) != nullptr);
  }
  // Figuren: Flaechenanteil im Quadrat, Mitte/Rand sinnvoll
  for (int fg = 0; fg < StarDust::kFigures; fg++) {
    int in = 0;
    const int N = 200;
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) in += StarDust::inside(fg, -1.0f + 2.0f * (i + 0.5f) / N, -1.0f + 2.0f * (j + 0.5f) / N);
    const float frac = (float)in / (N * N);
    printf("Figur %-15s Flaeche %.1f %% des Quadrats\n", StarDust::figure_name(fg), 100.0f * frac);
    CHECK(frac > 0.12f && frac < 0.70f);
    CHECK(!StarDust::inside(fg, 1.5f, 0.0f));  // ausserhalb
  }
  CHECK(StarDust::inside(0, 0.0f, 0.0f));     // Herz: Mitte innen
  CHECK(!StarDust::inside(0, 0.0f, 0.95f));   // Herz: Einkerbung oben
  CHECK(StarDust::inside(3, 0.0f, -0.8f));    // Baum: Stamm
  CHECK(!StarDust::inside(3, 0.6f, 0.6f));    // Baum: neben der Spitze
  CHECK(!StarDust::inside(4, 0.32f, 0.0f));   // Katze: Auge ausgespart
  Inputs in;
  {
    StarDust s(pi_layout::blocks, 3);
    Frame f;
    int seen[5] = {0, 0, 0, 0, 0};
    int max_formed = 0, formed_after_disp = 1 << 30, max_lit = 0;
    float t = 0;
    bool was_disp = false;
    for (int i = 0; i < 1500; i++) {  // 24 s
      s.set_inputs(in); s.update(16); s.render(f); t += 0.016f;
      seen[s.phase_]++;
      if (s.phase_ == StarDust::Hold) { max_formed = std::max(max_formed, s.formed()); { int bl = 0; for (int c = 0; c < SkinGeo::CELLS; c++) bl += std::max(s.rgb_[3 * c], std::max(s.rgb_[3 * c + 1], s.rgb_[3 * c + 2])) > 80; max_lit = std::max(max_lit, bl); } }
      if (s.phase_ == StarDust::Disperse && s.phase_t_ > 3.0f) { was_disp = true; formed_after_disp = std::min(formed_after_disp, s.formed()); }
    }
    printf("Phasen (Bilder): Staub %d, Sammeln %d, Halten %d, Zerfallen %d, Pause %d; formiert max %d von %d, hell %d Zellen, nach Zerfall %d\n", seen[0], seen[1], seen[2], seen[3], seen[4], max_formed, StarDust::kN, max_lit, formed_after_disp);
    for (int k = 0; k < 5; k++) CHECK(seen[k] > 0);
    CHECK(max_formed > StarDust::kN * 8 / 10);
    CHECK(was_disp && formed_after_disp < StarDust::kN / 5);
    CHECK(max_lit > 400 && max_lit < 8000);
    CHECK(s.cycles_ >= 1);
  }
  // Schuetteln laesst die Figur zerstieben
  {
    StarDust s(pi_layout::blocks, 3);
    run(s, in, 11.0f);
    CHECK(s.phase_ == StarDust::Hold || s.phase_ == StarDust::Gather);
    Inputs sh; sh.shake = 1.0f;
    run(s, sh, 0.2f);
    CHECK(s.phase_ == StarDust::Disperse || s.phase_ == StarDust::Rest);
  }
  // Figur bleibt aufrecht zur Schwerkraft: bei gekipptem Wuerfel aendern sich die Zielpunkte, die Mitte bleibt auf der Flaeche
  {
    StarDust a(pi_layout::blocks, 3), b(pi_layout::blocks, 3);
    Inputs tilt; tilt.down[0] = 0; tilt.down[1] = 0; tilt.down[2] = -1;
    Inputs rest; rest.down[0] = -0.577f; rest.down[1] = -0.577f; rest.down[2] = -0.577f;
    run(a, rest, 11.0f); run(b, tilt, 11.0f);
    float d = 0;
    for (int k = 0; k < StarDust::kN; k++) for (int i = 0; i < 3; i++) d += std::fabs(a.g_[k].tgt[i] - b.g_[k].tgt[i]);
    CHECK(d / StarDust::kN > 0.05f);
    float dc = 0;
    for (int i = 0; i < 3; i++) dc += std::fabs(a.centre_[i] - b.centre_[i]);
    CHECK(dc < 1e-4f);
  }
  // Zeit je Bild
  {
    StarDust s(pi_layout::blocks, 3);
    Frame f;
    double worst = 0, tot = 0;
    const int N = 1300;
    for (int i = 0; i < N; i++) {
      s.set_inputs(in);
      const auto t0 = std::chrono::steady_clock::now();
      s.update(16); s.render(f);
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      tot += ms; worst = std::max(worst, ms);
    }
    printf("Sternenstaub: %.3f ms je Bild (schlimmstes %.2f ms)\n", tot / N, worst);
  }
  // Determinismus
  {
    auto a = make_by_name("sternenstaub", pi_layout::blocks), b = make_by_name("sternenstaub", pi_layout::blocks);
    Frame fa, fb;
    for (int i = 0; i < 600; i++) { a->set_inputs(in); a->update(16); a->render(fa); b->set_inputs(in); b->update(16); b->render(fb); }
    CHECK(std::memcmp(fa.data(), fb.data(), (size_t)W * H * 3) == 0);
  }
  printf(g_fail ? "%d FEHLER\n" : "test_dust: alles ok\n", g_fail);
  return g_fail ? 1 : 0;
}
