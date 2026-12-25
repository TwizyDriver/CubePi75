// Anzeige beim Firmware-Update: Prozentzahl gross in Punktschrift auf allen sechs Flaechen (aufrecht lesbar), darunter ein
// Punktbalken und fuenf Punkte fuer die Schritte (Hochladen, Pruefen, Bauen, Tauschen, Neustart). Farbe je Schritt,
// bei Fehler rot ("ERR"), am Ende gruen ("OK"). Reines C++17, ohne Hardware.
#pragma once
#include "clockviz.h"
#include "fwstatus.h"
#include "skin.h"

namespace cube {

class FwProgress : public Animation {
 public:
  explicit FwProgress(const CubeLayout &layout);
  const char *name() const override { return "Firmware-Update"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void set_status(const fw::Status &s) { st_ = s; }
  const fw::Status &fw_status() const { return st_; }
  float time() const { return t_; }

 private:
  PanelMap pm_[6];
  TextFrame ff_;
  fw::Status st_;
  float t_ = 0;
  float shown_ = 0;  // angezeigter Fortschritt (laeuft dem gemeldeten sanft nach)
};

}  // namespace cube
