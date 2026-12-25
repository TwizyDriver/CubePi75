#include "pi_test.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pitest {
namespace {

struct Def {
  const char *name;
  const char *about;
};

const Def kDefs[] = {
    {"balken", "8 senkrechte Farbbalken: weiss gelb cyan gruen magenta rot blau schwarz. Stimmt die Reihenfolge nicht, --led-rgb-sequence aendern."},
    {"rot", "ganzes Panel rot. Gleichmaessig? Fremde Farben oder dunkle Streifen deuten auf Signalprobleme (Slowdown erhoehen)."},
    {"gruen", "ganzes Panel gruen: gleichmaessig, keine anderen Farben beigemischt?"},
    {"blau", "ganzes Panel blau: gleichmaessig, keine anderen Farben beigemischt?"},
    {"weiss", "ganzes Panel mittleres Weiss (Grau 128, schont die Stromversorgung). Farbstich? Helligkeit gleichmaessig?"},
    {"verlauf", "vier Streifen (weiss/rot/gruen/blau) mit Verlauf von 0 bis 255: weiche Stufen heisst gute Farbtiefe, harte Spruenge/Banding nicht."},
    {"rahmen", "weisser Rahmen und vier Eckmarken: links oben rot, rechts oben gruen, rechts unten blau, links unten gelb. Fehlt eine Kante, stimmt Spalten-/Zeilenzahl nicht."},
    {"mitte", "Mittellinien bei Zeile/Spalte 31 (cyan) und 32 (magenta). Doppelt oder versetzt heisst: Zeilenadressierung (E-Schalter/Multiplexing) falsch."},
    {"zeilen", "jede zweite Zeile weiss. Fehlen Zeilen oder erscheinen sie doppelt, ist die Zeilenadressierung falsch."},
    {"spalten", "jede zweite Spalte weiss. Fehler zeigen Taktprobleme (Slowdown, Kabel)."},
    {"schach", "Schachbrett 8x8. Quadrate scharf und gleich gross?"},
    {"diagonale", "zwei Diagonalen (weiss, rot) im Rahmen. Geknickte Linien heissen vertauschte Zeilen oder Spalten."},
    {"lauf", "eine Zeile und eine Spalte wandern ueber das schwarze Panel: Geisterbilder, Schatten oder Nachleuchten sichtbar?"},
    {"weissvoll", "ganzes Panel Vollweiss (255/255/255): hoechster Strom, Netzteil und Flackern bei voller Helligkeit pruefen. Nur kurz bei hoher Helligkeit laufen lassen."},
    {"farben", "jedes Panel eine eigene Vollfarbe, auch bei Rauschen lesbar: Block 0 (A) rot, 1 (B) gruen, 2 (C) blau, 3 (D) gelb, 4 (E) cyan, 5 (F) magenta. Weisser Block links oben = Panel-Ecke oben links."},
};
constexpr int kN = sizeof(kDefs) / sizeof(kDefs[0]);

using cube::Rgb;

class Test : public cube::Animation {
 public:
  explicit Test(int idx) : idx_(idx) {}
  const char *name() const override { return kDefs[idx_].name; }
  void update(uint32_t dt_ms) override { t_ms_ += dt_ms; }
  void render(cube::Frame &f) override {
    for (int b = 0; b < cube::FACES; b++)
      for (int y = 0; y < cube::FACE; y++)
        for (int x = 0; x < cube::FACE; x++) f.set_phys(b, x, y, idx_ == 14 ? farben(b, x, y) : pixel(x, y));
  }

 private:
  // Je Panel eine Vollfarbe (A rot, B gruen, C blau, D gelb, E cyan, F magenta) und links oben ein weisser 14x14-Block
  // mit schwarzem Punkt darin, damit man die Drehung jedes Panels sieht.
  static Rgb farben(int b, int x, int y) {
    static const Rgb col[6] = {{200, 0, 0}, {0, 200, 0}, {0, 0, 200}, {200, 200, 0}, {0, 200, 200}, {200, 0, 200}};
    if (x < 14 && y < 14) return (x >= 5 && x < 9 && y >= 5 && y < 9) ? Rgb{0, 0, 0} : Rgb{200, 200, 200};
    return col[b];
  }
  Rgb pixel(int x, int y) const {
    const Rgb K{0, 0, 0}, W{255, 255, 255};
    const int n = cube::FACE - 1;
    switch (idx_) {
      case 0: {  // balken
        static const Rgb bars[8] = {{255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0}, {255, 0, 255}, {255, 0, 0}, {0, 0, 255}, {0, 0, 0}};
        return bars[x / 8];
      }
      case 1: return {255, 0, 0};
      case 2: return {0, 255, 0};
      case 3: return {0, 0, 255};
      case 4: return {128, 128, 128};
      case 5: {  // verlauf
        const uint8_t v = (uint8_t)(x * 255 / n);
        switch (y / 16) {
          case 0: return {v, v, v};
          case 1: return {v, 0, 0};
          case 2: return {0, v, 0};
          default: return {0, 0, v};
        }
      }
      case 6: {  // rahmen
        if (x < 6 && y < 6) return {255, 0, 0};
        if (x > n - 6 && y < 6) return {0, 255, 0};
        if (x > n - 6 && y > n - 6) return {0, 0, 255};
        if (x < 6 && y > n - 6) return {255, 255, 0};
        if (x == 0 || y == 0 || x == n || y == n) return W;
        return K;
      }
      case 7: {  // mitte
        if (y == 31 || x == 31) return {0, 255, 255};
        if (y == 32 || x == 32) return {255, 0, 255};
        if (x == 0 || y == 0 || x == n || y == n) return {80, 80, 80};
        return K;
      }
      case 8: return (y & 1) ? K : W;
      case 9: return (x & 1) ? K : W;
      case 10: return (((x / 8) + (y / 8)) & 1) ? K : W;
      case 11: {  // diagonale
        if (x == y) return W;
        if (x + y == n) return {255, 0, 0};
        if (x == 0 || y == 0 || x == n || y == n) return {60, 60, 60};
        return K;
      }
      case 13: return W;  // weissvoll
      default: {  // lauf: eine Zeile und eine Spalte, je 60 ms ein Schritt
        const int step = (int)(t_ms_ / 60);
        const int ry = step % cube::FACE, cx = (step * 2) % cube::FACE;
        if (y == ry || x == cx) return W;
        return K;
      }
    }
  }
  int idx_;
  uint32_t t_ms_ = 0;
};

}  // namespace

const std::vector<std::string> &names() {
  static const std::vector<std::string> n = [] {
    std::vector<std::string> v;
    for (const auto &d : kDefs) v.push_back(d.name);
    return v;
  }();
  return n;
}

std::unique_ptr<cube::Animation> make(const std::string &name) {
  for (int i = 0; i < kN; i++)
    if (name == kDefs[i].name) return std::make_unique<Test>(i);
  return nullptr;
}

const char *about(const std::string &name) {
  for (const auto &d : kDefs)
    if (name == d.name) return d.about;
  return "";
}

}  // namespace pitest
