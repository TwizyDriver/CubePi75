// gifgen: rendert eine Animation als Bildfolge (PPM) in zwei Ansichten des Wuerfels (LED-Punkte, wie auf dem echten Wuerfel)
// und fuettert die Animationen mit simulierten Eingaben (Ton, Energie, Uhr, Wetter, Messwerte, Sport).
// Bauen (im Ordner pi/):  g++ -std=c++17 -O2 -Ianim -I. tools/gifgen.cpp $(ls anim/*.cpp) -lpthread -o gifgen
// Aufruf:  ./gifgen <animation> <bilder> <ms_je_bild> <warm_s> <ausgabeordner> [pixel_je_ansicht]
// Die GIF-Dateien baut tools/make_gifs.py daraus.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include <unistd.h>

#include "livecfg.h"
#include "audio.h"
#include "bild.h"
#include "energy.h"
#include "motion_sim.h"
#include "pi_layout.h"
#include "registry.h"
#include "sport.h"
#include "viz.h"
#include "world.h"
using namespace cube;

int main(int argc, char **argv) {
  if (argc < 6) { fprintf(stderr, "Aufruf: gifgen <animation> <bilder> <ms_je_bild> <warm_s> <ausgabeordner> [pixel_je_ansicht]\n"); return 2; }
  const std::string name = argv[1];
  const int frames = atoi(argv[2]), step_ms = atoi(argv[3]);
  const float warm_s = (float)atof(argv[4]);
  const std::string out = argv[5];
  const int S = argc > 6 ? atoi(argv[6]) : 240;
  std::unique_ptr<Animation> an;
  if (name.rfind("bild:", 0) == 0) {
    // bild:<Modus 0..3>:<Bewegung 0..10>  zeigt ein selbst gezeichnetes Beispiel-Emblem (Stern im Ring) mit dem gewaehlten Modus und Effekt
    int mode = 2, mv = 0;
    sscanf(name.c_str(), "bild:%d:%d", &mode, &mv);
    char tmpl[] = "/tmp/ggbildXXXXXX";
    const char *dir = mkdtemp(tmpl);
    if (!dir) { perror("mkdtemp"); return 1; }
    cube::bild::store().set_dir(dir);
    const int N = 128;
    std::vector<uint8_t> im((size_t)N * N * 3, 0);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        const float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1;
        const float r = std::hypot(dx, dy), a = std::atan2(dy, dx);
        const float star = 0.62f * (0.55f + 0.45f * std::cos(5.0f * (a + 1.5707963f)) * 0.5f + 0.2f);   // fuenfzackiger Stern
        uint8_t *p = &im[((size_t)y * N + x) * 3];
        if (r < star * 0.92f) { p[0] = 255; p[1] = (uint8_t)(150 + 90 * (0.5f - dy * 0.5f)); p[2] = 30; }
        else if (r > 0.80f && r < 0.94f) { p[0] = 30; p[1] = (uint8_t)(140 + 110 * (0.5f + dx * 0.5f)); p[2] = 255; }
      }
    std::string e;
    const std::string id = cube::bild::store().add_rgb("Emblem", mode, 0, N, N, im.data(), im.size(), e, 0, 0xFFFFFF, mv);
    if (id.empty()) { fprintf(stderr, "Bild: %s\n", e.c_str()); return 1; }
    cube::bild::store().set_current(id);
    an = make_by_name("bild", pi_layout::blocks);
  } else if (name == "energie") an = std::make_unique<EnergyViz>(pi_layout::blocks);   // nicht in der Namensliste (braucht Energiedaten)
  else an = make_by_name(name.c_str(), pi_layout::blocks);
  if (!an) { fprintf(stderr, "unbekannt: %s\n", name.c_str()); return 1; }

  AudioSim asim(3);
  AudioAnalyzer aan;
  EnergySim esim(40.0f);
  ClockSim clk(getenv("GIF_CLOCK") ? (float)atof(getenv("GIF_CLOCK")) * 3600.0f : 10 * 3600.0f + 8 * 60.0f);
  const float clk_speed = getenv("GIF_CLKSPEED") ? (float)atof(getenv("GIF_CLKSPEED")) : 60.0f;
  WeatherSim wsim(1.2f);
  int force_scene = -1;   // GIF_SCENE=0..5 erzwingt die Wetterlage und zeigt nur die Seite Temperatur (fuer Vorschaubilder)
  if (const char *es = getenv("GIF_SCENE")) {
    force_scene = atoi(es);
    cube::WeatherCfg wc; wc.minmax = wc.rain = wc.wind = false;
    cube::live_cfg().set_weather(wc);
  }
  if (getenv("GIF_CLOCKTEMP")) { cube::ClockCfg cc; cc.pages = cube::ClockCfg::kTemp; cc.fx = 0; cube::live_cfg().set_clock(cc); }   // Digitaluhr nur mit Temperaturseite
  if (const char *wp = getenv("GIF_WPAGE")) { cube::WeatherCfg wc; wc.page_s = atoi(wp); cube::live_cfg().set_weather(wc); }
  GaugeSim gsim;
  SportSim ssim(5, 3.0f);
  MotionSim msim(4);
  const bool use_motion = name == "musikfluessig" || name == "musikfeuerwerk" || name == "wuerfeln";   // Lagesensor simulieren: Fluessigkeit schwappt, Funken fallen
  Inputs in;
  auto step = [&](int dt_ms) {
    const float dt = dt_ms * 0.001f;
    int16_t s[256];
    for (int k = 0; k < dt_ms * 16 / 256; k++) { asim.generate(s, 256); aan.push(s, 256); }
    aan.fill(in);
    esim.step(dt); esim.fill(in);
    clk.step(dt * clk_speed); clk.fill(in);
    wsim.step(dt); wsim.fill(in);
    if (force_scene >= 0) in.weather = force_scene;
    if (getenv("GIF_FIXWX")) { in.weather_ok = true; in.temp_out = 7; in.temp_min = 6; in.temp_max = 13; in.rain_pct = 30; in.wind_kmh = 24; in.wind_deg = 247; in.weather = getenv("GIF_FIXWX")[0] - '0'; }   // feste Werte fuer Vorschaubilder
    in.tom_ok = true; in.tom_scene = (in.weather + 2) % 6; in.tom_min = in.temp_min + 1.5f; in.tom_max = in.temp_max + 2.0f; in.tom_rain = 40;   // Vorhersage fuer morgen (Beispiel)
    gsim.step(dt); gsim.fill(in);
    ssim.step(dt); ssim.fill(in);
    if (use_motion) { msim.step(dt); for (int i = 0; i < 3; i++) in.down[i] = msim.down()[i]; in.shake = msim.shake(); }
    an->set_inputs(in);
    an->update(dt_ms);
  };
  PanelMap pm[6]; make_panel_maps(pi_layout::blocks, pm);
  SkinGeo geo;
  for (int i = 0; i < (int)(warm_s * 1000 / 16); i++) step(16);
  const float s3 = 0.57735027f;
  const float views[2][3] = {{0.70710678f, -0.70710678f, 0}, {-0.40824829f, -0.40824829f, 0.81649658f}};
  const float scale = 100.0f * S / 420.0f;
  const int R = 2;
  for (int fi = 0; fi < frames; fi++) {
    for (int k = 0; k < step_ms / 16; k++) step(16);
    Frame fr; an->render(fr);
    std::vector<uint8_t> img((size_t)S * 2 * S * 3, 8);
    for (int v = 0; v < 2; v++) {
      const float *d = views[v];
      const float up[3] = {s3, s3, s3};
      float r[3] = {-d[1] * up[2] + d[2] * up[1], -d[2] * up[0] + d[0] * up[2], -d[0] * up[1] + d[1] * up[0]};
      const float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); for (int i = 0; i < 3; i++) r[i] /= rl;
      for (int fc = 0; fc < 6; fc++) {
        float n[3] = {0, 0, 0}; n[fc % 3] = fc < 3 ? 1.0f : -1.0f;
        const float facing = n[0] * d[0] + n[1] * d[1] + n[2] * d[2];
        if (facing < 0.05f) continue;
        const PanelMap &m = pm[fc];
        for (int vv = 0; vv < 64; vv++) for (int uu = 0; uu < 64; uu++) {
          float p[3]; for (int i = 0; i < 3; i++) p[i] = geo.g[fc].p0[i] + geo.g[fc].ru[i] * (uu + 0.5f) + geo.g[fc].rv[i] * (vv + 0.5f);
          const float sx = p[0] * r[0] + p[1] * r[1] + p[2] * r[2];
          const float sy = p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
          const uint8_t *c = fr.raw() + m.base + vv * m.dv + uu * m.du;
          const float shade = 0.55f + 0.45f * facing;
          const float cx = v * S + S / 2 + sx * scale, cy = S / 2 - sy * scale;
          const float rad = (S >= 300 ? 1.25f : 1.0f) * (0.75f + 0.5f * (1.0f - facing)) * (0.6f + 0.4f * facing) / (0.6f + 0.4f * facing) ;   // schraege Flaechen: groessere Punkte, sonst entstehen Spalten
          for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) {
            const int X = (int)std::floor(cx) + dx, Y = (int)std::floor(cy) + dy;
            if (X < v * S || X >= (v + 1) * S || Y < 0 || Y >= S) continue;
            const float dist = std::hypot(X + 0.5f - cx, Y + 0.5f - cy);
            const float w = std::max(0.0f, std::min(1.0f, rad + 0.5f - dist));
            if (w <= 0) continue;
            uint8_t *o = &img[((size_t)Y * S * 2 + X) * 3];
            for (int i = 0; i < 3; i++) { const float val = std::max(26.0f, std::min(255.0f, 255.0f * std::pow(c[i] / 255.0f, 0.72f) * shade * 1.1f)); o[i] = (uint8_t)std::max<float>(o[i], val * w); }
          }
        }
      }
    }
    char fn[512]; snprintf(fn, sizeof fn, "%s/f%03d.ppm", out.c_str(), fi);
    FILE *f = fopen(fn, "wb"); if (!f) { perror(fn); return 1; }
    fprintf(f, "P6\n%d %d\n255\n", S * 2, S); fwrite(img.data(), 1, img.size(), f); fclose(f);
  }
  return 0;
}
