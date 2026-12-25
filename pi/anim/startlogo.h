// Start-Animation: erst der Logo-Wuerfel (isometrischer LED-Wuerfel, 8x8 Punkte je Flaeche, baut sich von der vorderen Ecke aus auf),
// dann der Schriftzug "Cube" und "Pi75" in Punktschrift. Auf allen sechs Flaechen aufrecht lesbar. Reines C++17, ohne Hardware.
// Daten (Helligkeiten, Buchstaben, Farben) stehen in startlogo_data.h und werden von logo/make_logo.py erzeugt.
// finished() wird nach dem ersten Durchlauf wahr; die Animation laeuft danach von vorn weiter (wenn sie in der Liste gewaehlt wird).
#pragma once
#include <cstdint>

#include "clockviz.h"
#include "skin.h"

namespace cube {

class StartLogo : public Animation {
 public:
  explicit StartLogo(const CubeLayout &layout);
  const char *name() const override { return "Startlogo"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  bool finished() const { return done_; }
  // Abschnitte in Sekunden (Anfang, Ende); dazwischen kurze dunkle Pausen
  static constexpr float kLogoEnd = 3.8f, kWord1Begin = 4.0f, kWord1End = 6.1f, kWord2Begin = 6.3f, kTotal = 8.5f;
  float time() const { return t_; }
  void set_time(float t) { t_ = t; }  // zum Testen

 private:
  PanelMap pm_[6];
  TextFrame ff_;
  float t_ = 0;
  bool done_ = false;
  // Logo-Wuerfel: je Flaeche Ursprung O, Achsen A (u) und B (v) in Pixeleinheiten, dazu die Umkehrmatrix
  struct Hex { float ox, oy, i00, i01, i10, i11; };
  Hex hex_[3];
  float cell_px_;
};

}  // namespace cube
