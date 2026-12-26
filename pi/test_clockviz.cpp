// Prueft Uhr (Seitenwechsel, Einstellungen, Uebergang) und die Wetter-Tafeln.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unistd.h>

#include "anim.h"
#include "clockviz.h"
#include "livecfg.h"
#include "pi_layout.h"

using namespace cube;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FEHLER Zeile %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static long lit(Frame &f) {
  long n = 0;
  const uint8_t *p = f.raw();
  for (int i = 0; i < 384 * 64 * 3; i++) n += p[i];
  return n;
}

int main() {
  live_cfg().open("/tmp/test_clockviz.cfg", "");
  Inputs in;
  in.clock_s = 10 * 3600 + 8 * 60;
  in.date_wd = 5; in.date_d = 26; in.date_m = 12;
  in.weather_ok = true; in.temp_out = 3.4f; in.temp_min = -0.8f; in.temp_max = 5.2f; in.rain_pct = 72; in.wind_kmh = 18; in.wind_deg = 247; in.weather = 2;
  Frame f;
  // --- Uhr
  {
    ClockCfg c; c.pages = 7; c.page_s = 3; c.fx = 3;
    live_cfg().set_clock(c);
    DigitalClock d(pi_layout::blocks);
    int seen[3] = {0, 0, 0};
    float maxtr = 0;
    long mid_lit = 0, full_lit = 0;
    for (int i = 0; i < 60 * 40; i++) {   // 40 s bei 60 Bildern/s
      in.clock_s += 1.0f / 60;
      d.set_inputs(in); d.update(16); d.render(f);
      seen[d.page()]++;
      if (d.transition() > maxtr) maxtr = d.transition();
      if (i == 30) full_lit = lit(f);
      if (d.transition() > 0.95f && !mid_lit) mid_lit = lit(f);
    }
    CHECK(seen[0] && seen[1] && seen[2], "alle drei Seiten kommen vor (%d/%d/%d)", seen[0], seen[1], seen[2]);
    CHECK(maxtr > 0.95f, "Uebergang loest die Seite fast ganz auf (%.2f)", maxtr);
    CHECK(full_lit > 0 && mid_lit < full_lit / 3, "Seite ist beim Wechsel (fast) dunkel: %ld gegen %ld", mid_lit, full_lit);
    // nur Uhrzeit
    c.pages = 1; live_cfg().set_clock(c);
    DigitalClock d2(pi_layout::blocks);
    int other = 0;
    for (int i = 0; i < 60 * 30; i++) { d2.set_inputs(in); d2.update(16); d2.render(f); if (d2.page() != 0) other++; }
    CHECK(other == 0, "mit nur einer Seite bleibt es bei der Uhrzeit");
    // Temperaturseite nur mit Wetterdaten
    c.pages = 5; live_cfg().set_clock(c);
    Inputs nowx = in; nowx.weather_ok = false;
    DigitalClock d3(pi_layout::blocks);
    int temp = 0;
    for (int i = 0; i < 60 * 30; i++) { d3.set_inputs(nowx); d3.update(16); d3.render(f); if (d3.page() == 2) temp++; }
    CHECK(temp == 0, "ohne Wetterdaten keine Temperaturseite (%d)", temp);
    // Wetterseite im Dunkeln darf nicht abstuerzen und liefert Licht
    c.fx = 10; live_cfg().set_clock(c);
  }
  // --- Wetter
  {
    WeatherCfg w; w.page_s = 3; w.minmax = true; w.rain = true; w.wind = true;
    live_cfg().set_weather(w);
    WeatherViz v(pi_layout::blocks, 7);
    bool seen[4] = {false, false, false, false};
    for (int i = 0; i < 60 * 30; i++) { v.set_inputs(in); v.update(16); v.render(f); seen[v.page()] = true; }
    CHECK(seen[0] && seen[1] && seen[2] && seen[3], "Wetter: alle vier Seiten (%d%d%d%d)", seen[0], seen[1], seen[2], seen[3]);
    CHECK(lit(f) > 0, "Wetter leuchtet");
    w.minmax = false; w.rain = false; w.wind = false;
    live_cfg().set_weather(w);
    WeatherViz v2(pi_layout::blocks, 7);
    bool other = false;
    for (int i = 0; i < 60 * 20; i++) { v2.set_inputs(in); v2.update(16); v2.render(f); if (v2.page() != 0) other = true; }
    CHECK(!other, "nur Temperatur, wenn alle Zusatzseiten aus sind");
    // ohne Daten
    Inputs none = in; none.weather_ok = false; none.weather_place = false;
    WeatherViz v3(pi_layout::blocks, 7);
    for (int i = 0; i < 120; i++) { v3.set_inputs(none); v3.update(16); v3.render(f); }
    CHECK(!v3.icon(), "ohne Daten kein Symbol");
    CHECK(strcmp(v3.sign().txt[0], "ORT") == 0 && strcmp(v3.sign().txt[1], "--") == 0, "ohne Ort: ORT / --  (%s / %s)", v3.sign().txt[0], v3.sign().txt[1]);
    none.weather_place = true;
    for (int i = 0; i < 120; i++) { v3.set_inputs(none); v3.update(16); v3.render(f); }
    CHECK(strcmp(v3.sign().txt[0], "OFFLINE") == 0, "Ort ohne Daten: OFFLINE (%s)", v3.sign().txt[0]);
    // Texte der Seiten
    WeatherCfg w2; w2.page_s = 3; live_cfg().set_weather(w2);
    WeatherViz v4(pi_layout::blocks, 7);
    char seen_txt[4][32] = {"", "", "", ""};
    for (int i = 0; i < 60 * 30; i++) {
      v4.set_inputs(in); v4.update(16); v4.render(f);
      snprintf(seen_txt[v4.page()], 32, "%s|%s", v4.sign().txt[0], v4.sign().n > 1 ? v4.sign().txt[1] : "");
    }
    printf("Wetterseiten: %s ; %s ; %s ; %s\n", seen_txt[0], seen_txt[1], seen_txt[2], seen_txt[3]);
    CHECK(strstr(seen_txt[1], "-1o/5o") != nullptr, "Tief/Hoch gerundet: %s", seen_txt[1]);
    CHECK(strstr(seen_txt[2], "72%") != nullptr, "Regen: %s", seen_txt[2]);
    CHECK(strstr(seen_txt[3], "WIND SW") != nullptr && strstr(seen_txt[3], "18 KMH") != nullptr, "Wind: %s", seen_txt[3]);
    {
      // Symbol: je Wetterlage sichtbar und verschieden; nur auf der Temperaturseite
      WeatherCfg w3; w3.minmax = w3.rain = w3.wind = false; live_cfg().set_weather(w3);
      long sum[6];
      for (int sc = 0; sc < 6; sc++) {
        Inputs i2 = in; i2.weather = sc;
        WeatherViz v5(pi_layout::blocks, 7);
        for (int i = 0; i < 150; i++) { v5.set_inputs(i2); v5.update(16); v5.render(f); }
        CHECK(v5.icon(), "Symbol bei Wetterlage %d", sc);
        sum[sc] = lit(f);
      }
      int same = 0;
      for (int a1 = 0; a1 < 6; a1++) for (int b1 = a1 + 1; b1 < 6; b1++) if (sum[a1] == sum[b1]) same++;
      CHECK(same == 0, "alle sechs Bilder unterscheiden sich");
    }
    CHECK(strstr(seen_txt[0], "3oC") != nullptr, "Temperatur: %s", seen_txt[0]);
  }
  unlink("/tmp/test_clockviz.cfg");
  if (fails) { printf("%d Fehler\n", fails); return 1; }
  printf("Uhr und Wetter-Tafeln in Ordnung\n");
  return 0;
}
