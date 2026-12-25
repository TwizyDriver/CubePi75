// Test der Inbetriebnahme-Testmuster: Pixel an den erwarteten Stellen, alle Bloecke gleich, "lauf" bewegt sich.
#include <cstdio>
#include <cstring>

#include "pi_test.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

static cube::Frame fr;
static bool is(int b, int x, int y, int r, int g, int bl) {
  const cube::Rgb c = fr.get_phys(b, x, y);
  return c.r == r && c.g == g && c.b == bl;
}
static void render(const char *name, uint32_t t = 0) {
  auto a = pitest::make(name);
  if (!a) { printf("FEHLER: Muster %s fehlt\n", name); g_fail++; return; }
  fr.clear();
  a->update(t);
  a->render(fr);
}

int main() {
  CHECK(pitest::make("gibtsnicht") == nullptr);
  CHECK(pitest::names().size() == 15);
  for (const auto &n : pitest::names()) {
    CHECK(strlen(pitest::about(n)) > 20);
    render(n.c_str());
    if (n == "farben") continue;  // das einzige Muster mit je Block eigener Farbe
    // alle Bloecke gleich
    for (int b = 1; b < cube::FACES; b++)
      for (int y = 0; y < cube::FACE; y += 7)
        for (int x = 0; x < cube::FACE; x += 5) {
          const cube::Rgb a0 = fr.get_phys(0, x, y), ab = fr.get_phys(b, x, y);
          if (a0.r != ab.r || a0.g != ab.g || a0.b != ab.b) { printf("FEHLER: %s Block %d (%d,%d) weicht ab\n", n.c_str(), b, x, y); g_fail++; }
        }
  }
  render("balken");
  CHECK(is(0, 0, 10, 255, 255, 255) && is(3, 8, 63, 255, 255, 0) && is(5, 24, 0, 0, 255, 0) && is(2, 40, 5, 255, 0, 0) && is(1, 48, 5, 0, 0, 255) && is(4, 63, 0, 0, 0, 0));
  render("rot");   CHECK(is(2, 30, 30, 255, 0, 0));
  render("gruen"); CHECK(is(2, 30, 30, 0, 255, 0));
  render("blau");  CHECK(is(2, 30, 30, 0, 0, 255));
  render("weiss"); CHECK(is(2, 30, 30, 128, 128, 128));
  render("verlauf");
  CHECK(is(0, 0, 0, 0, 0, 0) && is(0, 63, 5, 255, 255, 255) && is(0, 63, 20, 255, 0, 0) && is(0, 63, 40, 0, 255, 0) && is(0, 63, 60, 0, 0, 255));
  CHECK(fr.get_phys(0, 32, 5).r > fr.get_phys(0, 16, 5).r);  // monoton
  render("rahmen");
  CHECK(is(0, 0, 0, 255, 0, 0) && is(0, 63, 0, 0, 255, 0) && is(0, 63, 63, 0, 0, 255) && is(0, 0, 63, 255, 255, 0));
  CHECK(is(0, 20, 0, 255, 255, 255) && is(0, 63, 20, 255, 255, 255) && is(0, 20, 20, 0, 0, 0));
  render("mitte");
  CHECK(is(0, 10, 31, 0, 255, 255) && is(0, 10, 32, 255, 0, 255) && is(0, 31, 10, 0, 255, 255) && is(0, 32, 10, 255, 0, 255) && is(0, 10, 10, 0, 0, 0));
  render("zeilen");   CHECK(is(0, 5, 0, 255, 255, 255) && is(0, 5, 1, 0, 0, 0) && is(0, 5, 62, 255, 255, 255));
  render("spalten");  CHECK(is(0, 0, 5, 255, 255, 255) && is(0, 1, 5, 0, 0, 0));
  render("schach");   CHECK(is(0, 0, 0, 255, 255, 255) && is(0, 8, 0, 0, 0, 0) && is(0, 8, 8, 255, 255, 255));
  render("diagonale");CHECK(is(0, 20, 20, 255, 255, 255) && is(0, 20, 43, 255, 0, 0) && is(0, 10, 30, 0, 0, 0));
  render("weissvoll"); CHECK(is(2, 30, 30, 255, 255, 255) && is(0, 0, 0, 255, 255, 255) && is(5, 63, 63, 255, 255, 255));
  render("farben");
  CHECK(is(0, 30, 30, 200, 0, 0) && is(1, 30, 30, 0, 200, 0) && is(2, 30, 30, 0, 0, 200) && is(3, 30, 30, 200, 200, 0) && is(4, 30, 30, 0, 200, 200) && is(5, 30, 30, 200, 0, 200));
  CHECK(is(2, 0, 0, 200, 200, 200) && is(2, 6, 6, 0, 0, 0) && is(2, 20, 0, 0, 0, 200) && is(2, 0, 20, 0, 0, 200));
  // lauf: Zeile/Spalte wandern
  render("lauf", 0);   CHECK(is(0, 0, 0, 255, 255, 255) && is(0, 30, 30, 0, 0, 0));
  render("lauf", 60);  CHECK(is(0, 2, 1, 255, 255, 255) && is(0, 30, 30, 0, 0, 0) && is(0, 5, 0, 0, 0, 0));
  render("lauf", 60 * 64); CHECK(is(0, 0, 0, 255, 255, 255));  // eine volle Runde
  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Testmuster in Ordnung\n");
  return 0;
}
