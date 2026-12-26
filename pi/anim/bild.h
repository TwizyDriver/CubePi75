// Eigene Bilder und GIFs auf dem Wuerfel. Zwei Teile:
//  - Store: Bildspeicher im Ordner bilder/ neben dem Programm (je Bild eine Datei .cimg, Name, Modus und Anpassung stehen im Kopf)
//  - BildAnim: die Animation "bild" zeigt das gewaehlte Bild in einem von vier Modi
//      0 Standard: Rundumbild (Mercator-aehnlich, "equirectangular") um die senkrechte Achse; GIFs laufen ueber alle Flaechen
//      1 Vertex:   Blick von der oberen Ecke; die drei oberen Flaechen zeigen zusammen ein durchgehendes Bild, die unteren von unten
//      2 Flat:     das ganze Bild aufrecht auf jeder Flaeche
//      3 Horizon:  wie Standard, aber an der Schwerkraft verankert (Lagesensor): bleibt aufrecht, wie man den Wuerfel auch kippt
//  Dazu je Bild ein Farbeffekt fx: 0 Original, 1 Invertiert, 2 Schwarzweiss, 3 Einfarbig (Helligkeit des Bildes in der Farbe col)
// Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "bildmotion.h"
#include "walk.h"
#include "skin.h"
#include "clockviz.h"

namespace cube {
namespace bild {

enum Mode { kStandard = 0, kVertex = 1, kFlat = 2, kHorizon = 3, kModes = 4 };
enum Fx { kFxOriginal = 0, kFxInvert = 1, kFxGray = 2, kFxTint = 3, kFxCount = 4 };

// Farbeffekt auf ein Pixel (3 Bytes) anwenden
void apply_fx(uint8_t *p, int fx, const uint8_t *col);

struct Image {
  std::string id, name;
  int w = 0, h = 0, n = 0;
  uint8_t fx = 0, col[3] = {255, 255, 255};  // Farbeffekt und Farbe (nur fuer fx = 3)
  uint8_t mode = 0, fit = 0;               // fit: 0 = Fuellen (Zuschnitt), 1 = Einpassen (Seitenverhaeltnis, Rand schwarz)
  uint8_t motion = 0;                      // Bewegungseffekt (Mv aus bildmotion.h), 0 = keiner
  std::vector<uint16_t> delay_ms;           // je Bild
  std::shared_ptr<const std::vector<uint8_t>> rgb;  // n * w * h * 3
};

struct Meta {
  std::string id, name;
  int w = 0, h = 0, n = 0;
  uint8_t mode = 0, fit = 0;
  uint8_t fx = 0, col[3] = {255, 255, 255};
  uint8_t motion = 0;
  uint32_t bytes = 0;
};

class Store {
 public:
  static constexpr int kMaxImages = 40;
  static constexpr size_t kMaxUpload = 12u << 20;  // Bytes eines Hochladens
  // Ordner anlegen (falls noetig), vorhandene Bilder einlesen, zuletzt gewaehltes Bild merken. owner_like: Besitzer dieses Pfads bekommen neue Dateien.
  bool set_dir(const std::string &dir, const std::string &owner_like = "");
  std::string list_json();
  // Bild aus RGB-Daten (w*h*3 Bytes) bzw. aus einer GIF-Datei ablegen. Rueckgabe: id, bei Fehler "" und err.
  std::string add_rgb(const std::string &name, int mode, int fit, int w, int h, const uint8_t *rgb, size_t len, std::string &err, int fx = 0, int col = 0xFFFFFF, int motion = 0);
  std::string add_gif(const std::string &name, int mode, int fit, const uint8_t *d, size_t len, std::string &err, int fx = 0, int col = 0xFFFFFF, int motion = 0);
  bool update(const std::string &id, int mode, int fit, const std::string *name, int fx = -1, int col = -1, int motion = -1);  // -1 = nicht aendern; col = 0xRRGGBB
  bool remove(const std::string &id);
  bool set_current(const std::string &id);
  std::shared_ptr<const Image> current();
  std::string current_id();
  uint32_t generation();   // zaehlt bei jeder Aenderung des gezeigten Bildes hoch
  int count();
  bool thumb_bmp(const std::string &id, std::string &out);  // erstes Bild, hoechstens 96 Pixel, als BMP

 private:
  std::string path_of(const std::string &id) const { return dir_ + "/" + id + ".cimg"; }
  std::string write_new(const std::string &name, int mode, int fit, int fx, int col, int motion, int w, int h, int n, const std::vector<uint16_t> &delays, const uint8_t *rgb, std::string &err);
  std::shared_ptr<Image> read_image(const std::string &id) const;
  bool read_meta(const std::string &id, Meta &m) const;
  void give_owner(const std::string &path) const;
  void save_current() const;
  std::string list_json_locked() const;
  std::mutex mu_;
  std::string dir_;
  unsigned owner_uid_ = (unsigned)-1, owner_gid_ = (unsigned)-1;
  std::vector<Meta> meta_;
  std::string cur_id_;
  std::shared_ptr<const Image> cur_;
  uint32_t gen_ = 1;
};

Store &store();   // eine Instanz fuer das ganze Programm
std::string clean_name(const std::string &s);

class BildAnim : public InputAnimation {
 public:
  explicit BildAnim(const CubeLayout &layout);
  const char *name() const override { return "Eigene Bilder"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  // Zum Testen: Bildkoordinate (0..1) des Pixels (u,v) der Flaeche im aktuellen Modus; false = dort bleibt es schwarz
  bool uv_of(int face, int u, int v, float &ou, float &ov) const;
  int mode() const { return img_ ? img_->mode : -1; }
  int motion() const { return img_ ? img_->motion : 0; }
  void force_motion(int mv) { motion_.set(mv, 777u); }   // nur fuer --bench: Effekt erzwingen, ohne die Bilddatei zu aendern
  const BildMotion &motion_state() const { return motion_; }

 private:
  void reload();
  void build_static();
  bool map_pixel(int face, int idx, const float p[3], float &u, float &v) const;
  int frame_index() const;
  PanelMap pm_[6];
  TextFrame ff_;
  SkinGeo geo_;
  std::vector<float> pos_;        // 6 * 4096 * 3: Raumposition je Pixel
  std::vector<float> tu_, tv_;    // Bildkoordinate je Pixel fuer die festen Modi (tu < 0: schwarz)
  std::shared_ptr<const Image> img_;
  uint32_t gen_ = 0;
  float t_ms_ = 0;
  float up_s_[3] = {0.57735027f, 0.57735027f, 0.57735027f};  // geglaettete "Oben"-Richtung (Wuerfelsystem)
  float rot_[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};               // Drehung Oben -> Ruhelage (Horizon)
  float pulse_ = 0;
  BildMotion motion_;
  std::vector<uint8_t> cells_, cells2_;   // Zellspeicher vor und nach dem Bewegungseffekt (nur bei aktivem Effekt)
};

}  // namespace bild
}  // namespace cube
