// Anzeigen, die Daten von aussen darstellen: Musik (16 Frequenzbaender) und Energie (Akku, Sonne, Netz).
// Beide ordnen die Wuerfelhaut nach Hoehe: 0 = untere Ecke, 1 = obere Ecke (Diagonale (1,1,1)).
// Daten kommen ueber Animation::set_inputs (echtes Mikrofon/Home Assistant oder Simulation).
#pragma once
#include <cstdint>

#include "anim.h"
#include "effects.h"
#include "skin.h"

namespace cube {

class VizBase : public Animation {
 public:
  void set_inputs(const Inputs &in) override { in_ = in; }
  Inputs in_;

 protected:
  VizBase(const CubeLayout &layout);
  // Hoehe 0..1024 je Pixel: h = h0[face] + hu[face]*u + hv[face]*v
  PanelMap pm_[6];
  int h0_[6], hu_[6], hv_[6];
};

class MusicViz : public VizBase {
 public:
  explicit MusicViz(const CubeLayout &layout);
  ~MusicViz();
  MusicViz(const MusicViz &) = delete;
  MusicViz &operator=(const MusicViz &) = delete;
  const char *name() const override { return "Musik"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  float bar(int i) const { return bar_[i]; }
  float peak(int i) const { return peak_[i]; }
  int band_of(int cell) const { return band_ ? band_[cell] : -1; }

 private:
  uint8_t *band_ = nullptr;  // je Zelle: Frequenzband 0..15 (gespiegelt um die Achse)
  float bar_[16] = {}, peak_[16] = {}, peak_hold_[16] = {};
  float ring_ = 2.0f, flash_ = 0;
  uint32_t last_beat_ = 0;
  float hue_ = 0, t_ = 0;
  uint8_t pal_[256][3];
};

// Musikkreis: auf jeder Flaeche derselbe bunte Ring. Die 16 Frequenzbaender schlagen als Zacken nach aussen aus (Bass unten, Hoehen oben,
// links/rechts gespiegelt), der Farbton laeuft mit dem Winkel und dreht sich, jeder Schlag laesst den Ring aufblitzen und den Farbton springen.
// Ohne Ton bleibt ein ruhig atmender Regenbogenring stehen.
class MusicRing : public VizBase {
 public:
  explicit MusicRing(const CubeLayout &layout);
  const char *name() const override { return "Musikkreis"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  float radius_at(float t) const;   // Ringradius in Pixeln bei Winkelposition t (0 = unten, 1 = oben), fuer Tests
  static constexpr int kBins = 128;

 private:
  float bar_[16] = {}, peak_[16] = {}, peak_hold_[16] = {};
  float lvl_ = 0, flash_ = 0, hue_ = 0, t_ = 0;
  uint32_t last_beat_ = 0;
  float prof_[kBins + 1], pk_[kBins + 1];   // je Winkel: Ringradius und Spitzenmarke
  float ang_[FACE * FACE], rad_[FACE * FACE];  // je Pixel (kanonisch): Winkelposition 0..1 und Abstand von der Mitte
};

class EnergyViz : public VizBase {
 public:
  explicit EnergyViz(const CubeLayout &layout);
  const char *name() const override { return "Energie"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

 private:
  float soc_ = 0.5f, pv_ = 0, batt_ = 0, grid_ = 0;  // geglaettet
  float t_ = 0, flow_ = 0, tick_ = 0;
  uint32_t seed_ = 1;
};

}  // namespace cube
