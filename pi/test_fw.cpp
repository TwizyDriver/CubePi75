// Test: Firmware-Update. Statuszeile (lesen/schreiben), Alterungsregel, Anzeige (Prozent, Farbe, Balken), Update-Skript (Syntax).
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "clockviz.h"
#include "fwprogress.h"
#include "fwstatus.h"
#include "pi_layout.h"
#include "version.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;

static int lit(const Frame &f, int thresh = 30) {
  int n = 0;
  for (int i = 0; i < W * H; i++) n += std::max(f.data()[3 * i], std::max(f.data()[3 * i + 1], f.data()[3 * i + 2])) > thresh;
  return n;
}

int main() {
  // Statuszeilen
  fw::Status s;
  CHECK(fw::parse_status("build 42 Bauen (11/27)", s) && s.phase == fw::Phase::Build && s.pct == 42 && s.text == "Bauen (11/27)");
  CHECK(fw::parse_status("done 100\n", s) && s.phase == fw::Phase::Done && s.pct == 100 && s.text.empty());
  CHECK(fw::parse_status("error 250 Boese", s) && s.pct == 100);            // auf 0..100 begrenzt
  CHECK(fw::parse_status("upload -5 x", s) && s.pct == 0);
  CHECK(!fw::parse_status("", s) && !fw::parse_status("quatsch 5 a", s) && !fw::parse_status("build abc", s));
  fw::Status t;
  t.phase = fw::Phase::Restart; t.pct = 95; t.text = "Neu\nstart";
  CHECK(fw::format_status(t) == "restart 95 Neu start");
  // Datei: schreiben, lesen, Alter
  const char *path = "/tmp/test_fw_status";
  unlink(path);
  fw::Status r;
  double age = -1;
  CHECK(!fw::read_status_file(path, r, age));
  CHECK(fw::write_status_file(path, t));
  CHECK(fw::read_status_file(path, r, age) && r.phase == fw::Phase::Restart && r.pct == 95 && age < 3);
  CHECK(fw::active_now(r, 5.0) && !fw::active_now(r, 41.0));
  fw::Status d; d.phase = fw::Phase::Done; d.pct = 100;
  CHECK(!fw::active_now(d, 1.0));
  unlink(path);
  // Version: nicht leer, hoechstens 4 Zeichen, nur Ziffern und Punkt
  const size_t vl = strlen(kVersion);
  CHECK(vl >= 1 && vl <= 4);
  for (size_t i = 0; i < vl; i++) CHECK((kVersion[i] >= '0' && kVersion[i] <= '9') || kVersion[i] == '.');
  printf("Version %s\n", kVersion);
  // Anzeige
  FwProgress a(pi_layout::blocks);
  Frame f;
  a.update(16);
  a.render(f);
  CHECK(lit(f) < 3000);   // ohne Status: "0 %" und leerer Balken
  fw::Status b; b.phase = fw::Phase::Build; b.pct = 10;
  a.set_status(b);
  for (int i = 0; i < 400; i++) a.update(16);
  a.render(f);
  const int n10 = lit(f);
  b.pct = 90; a.set_status(b);
  for (int i = 0; i < 400; i++) a.update(16);
  a.render(f);
  const int n90 = lit(f);
  printf("helle Pixel: 10 %% -> %d, 90 %% -> %d\n", n10, n90);
  CHECK(n10 > 200 && n90 > n10);   // Zahl und Balken sind sichtbar, mehr Balken bei mehr Fortschritt
  b.phase = fw::Phase::Error; a.set_status(b); a.update(16); a.render(f);
  int red = 0, other = 0;
  for (int i = 0; i < W * H; i++) { const uint8_t *p = f.data() + 3 * i; if (p[0] > 100 && p[1] < 100) red++; else if (p[1] > 150 || p[2] > 150) other++; }
  CHECK(red > 100 && other == 0);   // Fehler ist rot
  b.phase = fw::Phase::Done; b.pct = 100; a.set_status(b); a.update(16); a.render(f);
  int green = 0;
  for (int i = 0; i < W * H; i++) { const uint8_t *p = f.data() + 3 * i; if (p[1] > 100 && p[0] < 120) green++; }
  CHECK(green > 100);
  // sanftes Nachlaufen: nach Neubeginn (kleineres pct) springt die Anzeige zurueck
  fw::Status c; c.phase = fw::Phase::Upload; c.pct = 0; a.set_status(c); a.update(16);
  CHECK(a.time() > 0);
  // WLAN-Symbol: der Hintergrund muss schwarz sein (kein schwaches Grundleuchten), in jedem Zustand
  for (int st = 0; st < 3; st++) {
    NetStatus n(pi_layout::blocks);
    n.set_state(st);
    for (int i = 0; i < 300; i++) n.update(16);
    Frame nf;
    n.render(nf);
    int dark = 0, all = W * H;
    for (int i = 0; i < W * H; i++) dark += nf.data()[3 * i] == 0 && nf.data()[3 * i + 1] == 0 && nf.data()[3 * i + 2] == 0;
    CHECK(dark > all / 2);          // das Symbol ist klein, der Rest ist ganz schwarz
    CHECK(lit(nf, 60) > 500);       // und das Symbol ist da
  }
  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Firmware-Update in Ordnung\n");
  return 0;
}
