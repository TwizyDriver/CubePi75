// GIF-Decoder und Verkleinern fuer eigene Bilder. Reines C++17, ohne Bibliotheken.
// Der Decoder legt alle Teilbilder zu fertigen Vollbildern zusammen (Transparenz, Entsorgungsarten, Interlace) und verkleinert sie.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cube {
namespace bild {

struct Decoded {
  int w = 0, h = 0;                 // Groesse nach dem Verkleinern
  std::vector<uint16_t> delay_ms;   // je Bild
  std::vector<uint8_t> rgb;         // n * w * h * 3
};

// Flaechenmittel-Verkleinerung eines RGB-Bildes (dw <= sw, dh <= sh; sonst werden Pixel wiederholt)
void box_scale(const uint8_t *src, int sw, int sh, int dw, int dh, uint8_t *dst);

// GIF lesen. max_side: laengste Seite nach dem Verkleinern, max_frames: hoechstens so viele Bilder (mehr werden gleichmaessig
// ausgeduennt, die Anzeigedauer bleibt gleich). false mit Meldung in err bei kaputten oder zu grossen Dateien.
bool decode_gif(const uint8_t *d, size_t n, int max_side, int max_frames, Decoded &out, std::string &err);

}  // namespace bild
}  // namespace cube
