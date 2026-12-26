// Prueft den Controller-Kern: Tasten, Steuerkreuz, Stick, Flanken, eine Richtung zugleich, Umrechnung auf die Wuerfelflaechen.
#include <cmath>
#include <cstdio>

#include "art.h"
#include "games.h"
#include "pi_layout.h"
#include "toys.h"
#include "pad.h"
#include "skin.h"

using namespace cube;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FEHLER Zeile %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static const uint16_t EV_KEY_ = 1, EV_ABS_ = 3, HAT0X = 0x10, HAT0Y = 0x11, ABSX = 0, ABSY = 1;

int main() {
  {  // Tasten mit Flanken
    PadState p;
    p.feed(EV_KEY_, 0x130, 1);
    CHECK((p.held() & kPadSouth) && (p.held() & kPadMain), "South gehalten");
    CHECK(p.take_press() & kPadSouth, "South neu gedrueckt");
    CHECK(p.take_press() == 0, "Flanke nur einmal");
    p.feed(EV_KEY_, 0x130, 1);   // Wiederholung (value 2/1) ist keine neue Flanke
    CHECK(p.take_press() == 0, "kein zweites Druecken bei gehaltener Taste");
    p.feed(EV_KEY_, 0x130, 0);
    CHECK(!(p.held() & kPadSouth), "South losgelassen");
    p.feed(EV_KEY_, 0x133, 1);
    CHECK((p.held() & kPadNorth) && (p.held() & kPadSide), "North = Zweittaste");
    p.feed(EV_KEY_, 0x136, 1); p.feed(EV_KEY_, 0x137, 1); p.feed(EV_KEY_, 0x13b, 1); p.feed(EV_KEY_, 0x13a, 1);
    CHECK((p.held() & kPadL) && (p.held() & kPadR) && (p.held() & kPadStart) && (p.held() & kPadSelect), "Schulter, Start, Select");
    CHECK(p.last_code() == 0x13a, "letzte Taste gemerkt: 0x%X", p.last_code());
  }
  {  // Steuerkreuz als Hat, Diagonale -> eine Richtung (die zuletzt hinzugekommene Achse)
    PadState p;
    p.feed(EV_ABS_, HAT0X, 1);
    CHECK(p.dx() == 1 && p.dy() == 0 && (p.held() & kPadRight), "rechts");
    CHECK(p.take_press() & kPadRight, "Richtung rechts neu");
    p.feed(EV_ABS_, HAT0Y, -1);
    CHECK(p.dx() == 1 && p.dy() == -1, "schraeg: dx und dy beide gesetzt");
    CHECK((p.held() & kPadUp) && !(p.held() & kPadRight), "Taste: oben kam zuletzt hinzu, nur oben");
    CHECK(p.take_press() & kPadUp, "Richtung oben neu");
    p.feed(EV_ABS_, HAT0Y, 0);
    CHECK(p.dx() == 1 && p.dy() == 0 && (p.held() & kPadRight), "oben losgelassen: wieder rechts (noch gehalten)");
    p.feed(EV_ABS_, HAT0X, 0);
    CHECK(p.dx() == 0 && p.dy() == 0 && (p.held() & kPadDirs) == 0, "alles los");
  }
  {  // Steuerkreuz als Tasten (BTN_DPAD_*)
    PadState p;
    p.feed(EV_KEY_, 0x222, 1);
    CHECK(p.dx() == -1 && (p.held() & kPadLeft), "BTN_DPAD_LEFT");
    p.feed(EV_KEY_, 0x222, 0);
    p.feed(EV_KEY_, 0x221, 1);
    CHECK(p.dy() == 1 && (p.held() & kPadDown), "BTN_DPAD_DOWN");
  }
  {  // Stick mit Wertebereich 0..255 (Mitte 127,5): Totzone
    PadState p;
    p.set_abs_range(0, 0, 255); p.set_abs_range(1, 0, 255);
    p.feed(EV_ABS_, ABSX, 128); p.feed(EV_ABS_, ABSY, 127);
    CHECK(p.dx() == 0 && p.dy() == 0, "Stick in der Mitte");
    p.feed(EV_ABS_, ABSX, 255);
    CHECK(p.dx() == 1, "Stick rechts");
    p.feed(EV_ABS_, ABSX, 128); p.feed(EV_ABS_, ABSY, 0);
    CHECK(p.dy() == -1 && p.dx() == 0, "Stick oben");
    p.feed(EV_ABS_, ABSX, 170);   // 0.33: noch in der Totzone
    CHECK(p.dx() == 0, "kleiner Ausschlag zaehlt nicht");
    // Steuerkreuz hat Vorrang vor dem Stick
    p.feed(EV_ABS_, HAT0X, -1);
    CHECK(p.dx() == -1, "Kreuz vor Stick");
  }
  {  // Umrechnung auf die Flaechen: Richtungen stehen in der Flaechenebene, senkrecht zueinander, "unten" = Fallrichtung
    SkinGeo sk;
    FaceVec fv[6];
    face_vectors(fv);
    for (int f = 0; f < 6; f++) {
      float n[3] = {0, 0, 0};
      n[f % 3] = SkinGeo::sign(f);
      float dn[3], up[3], rt[3], lf[3];
      CHECK(pad_heading(f, 0, 1, dn) && pad_heading(f, 0, -1, up) && pad_heading(f, 1, 0, rt) && pad_heading(f, -1, 0, lf), "Flaeche %d: Richtungen", f);
      float d[3] = {fv[f].ru[0] + fv[f].rv[0], fv[f].ru[1] + fv[f].rv[1], fv[f].ru[2] + fv[f].rv[2]};
      SkinGeo::normalize(d);
      CHECK(SkinGeo::dot(dn, d) > 0.999f, "Flaeche %d: unten ist die Fallrichtung (%.3f)", f, SkinGeo::dot(dn, d));
      CHECK(SkinGeo::dot(up, dn) < -0.999f && SkinGeo::dot(rt, lf) < -0.999f, "Flaeche %d: gegenueber", f);
      CHECK(std::fabs(SkinGeo::dot(dn, rt)) < 1e-3f && std::fabs(SkinGeo::dot(dn, n)) < 1e-3f && std::fabs(SkinGeo::dot(rt, n)) < 1e-3f, "Flaeche %d: senkrecht, in der Ebene", f);
      // rechts = n x d (von aussen gesehen)
      float r[3] = {n[1] * d[2] - n[2] * d[1], n[2] * d[0] - n[0] * d[2], n[0] * d[1] - n[1] * d[0]};
      CHECK(SkinGeo::dot(rt, r) > 0.999f, "Flaeche %d: rechts von aussen gesehen", f);
    }
    float x[3];
    CHECK(!pad_heading(0, 0, 0, x), "keine Richtung");
  }
  {  // Gitter: pad_grid_dir waehlt geradeaus/links/rechts, bleibt in der Flaechenebene
    float h[3], out[3], want[3];
    for (int f = 0; f < 6; f++) {
      CHECK(pad_heading(f, 1, 0, h), "Flaeche %d", f);   // aktuelle Richtung: rechts
      CHECK(pad_grid_dir(f, 1, 0, h, out) && SkinGeo::dot(out, h) > 0.999f, "Flaeche %d: weiter geradeaus", f);
      CHECK(pad_heading(f, 0, 1, want), "Flaeche %d", f);
      CHECK(pad_grid_dir(f, 0, 1, h, out) && SkinGeo::dot(out, want) > 0.7f, "Flaeche %d: nach unten abbiegen (%.2f)", f, SkinGeo::dot(out, want));
      CHECK(SkinGeo::dot(out, h) < 0.1f, "Flaeche %d: Kehrtwende vermieden", f);
    }
  }
  {  // Tron: der Spieler (Rad 0) faehrt nur dann in die gedrueckte Richtung, wenn ein Controller da ist; er stirbt nie am eigenen Heck beim Stehen
    Tron t(pi_layout::blocks, 4);
    Inputs in;
    in.pad_on = true;
    in.pad_dx = 1;
    t.set_inputs(in);
    float p0[3] = {t.c_[0].p[0], t.c_[0].p[1], t.c_[0].p[2]};
    const int face0 = t.c_[0].face;
    for (int i = 0; i < 3; i++) t.tick();
    float d[3] = {t.c_[0].p[0] - p0[0], t.c_[0].p[1] - p0[1], t.c_[0].p[2] - p0[2]};
    const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    CHECK(!t.c_[0].alive || l > 0.01f, "Tron: Spielerrad bewegt sich nicht");
    if (t.c_[0].alive && t.c_[0].face == face0) {
      float want[3];
      pad_heading(face0, 1, 0, want);
      CHECK(SkinGeo::dot(d, want) / std::max(l, 1e-6f) > 0.5f, "Tron: Rad faehrt nicht nach rechts (%.2f)", SkinGeo::dot(d, want) / std::max(l, 1e-6f));
    }
    // ohne Controller laufen alle vier Raeder autonom, ueber viele Runden
    Tron a(pi_layout::blocks, 4);
    Inputs none;
    a.set_inputs(none);
    for (int i = 0; i < 60 * 60; i++) a.update(16);
    CHECK(a.rounds() >= 1, "Tron: ohne Controller keine Runde zu Ende");
  }
  {  // Schlange: mit Controller folgt der Kopf der Richtung, ohne frisst sie selbst Aepfel
    Snake s(pi_layout::blocks, 6);
    Inputs in;
    in.pad_on = true;
    in.pad_dx = 1;
    s.set_inputs(in);
    for (int i = 0; i < 30; i++) s.update(16);
    float want[3];
    pad_heading(s.face_, 1, 0, want);
    CHECK(SkinGeo::dot(s.h_, want) > 0.5f, "Schlange: Kopf nicht nach rechts (%.2f)", SkinGeo::dot(s.h_, want));
    Snake a(pi_layout::blocks, 6);
    Inputs none;
    a.set_inputs(none);
    for (int i = 0; i < 60 * 90; i++) a.update(16);
    CHECK(a.eaten_ + a.games_ >= 2, "Schlange: frisst ohne Controller nichts (%d)", a.eaten_);
  }
  if (fails == 0) printf("Controller-Kern in Ordnung\n");
  return fails ? 1 : 0;
}
