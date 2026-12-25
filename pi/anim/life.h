// "Kuenstliches Leben" auf der Wuerfelhaut: Physarum, Lenia und Kuramoto. Reines C++17, ohne Hardware.
// Alle drei rechnen auf der Oberflaeche des Wuerfels und kennen ueber die Kanten hinweg ihre Nachbarn, die Muster laufen also ohne Naht
// von Flaeche zu Flaeche. An den 8 Ecken treffen nur 3 Flaechen (270 Grad) zusammen: dort entstehen Defekte, Wirbel und Knoten.
//   Physarum  Schleimpilz: Tausende Agenten folgen ihren eigenen Spuren und bauen ein Adernetz.
//   Lenia     weiches Game of Life: Flecken gleiten, teilen sich und kreisen umeinander (Faltung mit Ringkern + Wachstumsfunktion).
//   Kuramoto  gekoppelte Oszillatoren mit Phasenverzoegerung: die Phase als Farbe laeuft als Spiralen und Wellen ueber den Wuerfel.
#pragma once
#include <cstddef>
#include <cstdint>

#include "anim.h"
#include "effects.h"

namespace cube {

// Speicher fuer die Simulationen: bei prefer_internal schneller RAM, solange davon genug uebrig bleibt, sonst PSRAM. Auf dem PC: Heap.
void *life_alloc(size_t bytes, bool prefer_internal);
void life_free(void *p);

// Gemeinsamer Arbeitsspeicher (48 KB, nach Moeglichkeit interner RAM) fuer Physarum, Lenia und Kuramoto: es ist immer nur eine aktiv.
// Wer ihn nach einer anderen Animation anfordert, bekommt fresh=true (Speicher ist genullt) und faengt von vorn an.
constexpr size_t kLifePoolBytes = 2 * 6 * 64 * 64;  // 48 KB: Korallen (4 Felder 16 Bit) oder zwei Bildebenen
uint8_t *life_pool_acquire(const void *owner, bool &fresh);
// Vergisst den aktuellen Besitzer: die naechste Animation, die den Speicher holt, faengt neu an (siehe life.cpp)
void life_pool_reset();

struct LifeFace {  // Lage von Pixel (0,0) und Schritte in u und v (Wuerfelkoordinaten, Kantenlaenge 2)
  float p0[3], ru[3], rv[3];
};
void life_faces(LifeFace out[6]);

// Zellen der Wuerfelhaut (n x n je Flaeche, Zellindex = Flaeche*n*n + v*n + u) und ihre Nachbarn im Raum (3D-Abstand <= radius Zellen).
// dist[k] = Abstand / Radius * 255. Die Nachbarschaft ist ueber die Kanten hinweg vollstaendig.
class SurfaceGraph {
 public:
  // Nachbarn mit Abstand zwischen rmin*Radius und rmax*Radius (Anteile 0..1; Lenias Ringkern ist ausserhalb von 0.17..0.88 fast null)
  SurfaceGraph(int n, float radius_cells, float rmin = 0.0f, float rmax = 1.0f);
  ~SurfaceGraph();
  SurfaceGraph(const SurfaceGraph &) = delete;
  SurfaceGraph &operator=(const SurfaceGraph &) = delete;
  int n, cells;
  float radius;
  uint32_t *off = nullptr;  // cells + 1
  uint16_t *idx = nullptr;  // Nachbarzellen
  uint8_t *dist = nullptr;
  uint32_t count() const { return off ? off[cells] : 0; }
};

// ------------------------------------------------------------------- Physarum
class Physarum : public Animation {
 public:
  explicit Physarum(const CubeLayout &layout, uint32_t seed = 1);
  ~Physarum();
  Physarum(const Physarum &) = delete;
  Physarum &operator=(const Physarum &) = delete;
  const char *name() const override { return "Physarum"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int CELLS = 6 * FACE * FACE;
  #ifndef PHY_AGENTS
#define PHY_AGENTS 4000
#endif
  static constexpr int kAgents = PHY_AGENTS;
  static constexpr uint32_t kStepMs = 33;  // 30 Simulationsschritte/s
  struct Agent { float p[3]; float h[3]; int8_t face; };

  void step();
  void reseed();
  uint8_t *trail_ = nullptr;  // 6 x 64 x 64, im gemeinsamen Arbeitsspeicher
  bool ensure();              // Speicher anfordern (nach Besitzerwechsel Neustart)
  void respawn(Agent &a, int margin, int span);
  Agent *ag_ = nullptr;
  uint16_t edge_[6][4][FACE];  // Zelle hinter der Kante: edge 0 = u=63, 1 = v=63, 2 = u=0, 3 = v=0, Index = Position entlang der Kante
  LifeFace g_[6];
  // Agent ueber eine Kante bewegen: face/p/h werden angepasst (h bleibt Einheitsvektor in der Flaechenebene)
  void settle(float p[3], float h[3], int &face) const;
  int cell_of(const float p[3], int face) const;

 private:
  uint32_t rbits();
  float rnd();
  PanelMap pm_[6];
  uint32_t rng_;
  uint32_t acc_ms_ = 0, t_ms_ = 0;
  int steps_since_seed_ = 0;
  struct Pal { uint8_t c[256][3]; } pal_;
};

// ------------------------------------------------------------------- Lenia
class Lenia : public Animation {
 public:
  explicit Lenia(const CubeLayout &layout, uint32_t seed = 1);
  ~Lenia();
  Lenia(const Lenia &) = delete;
  Lenia &operator=(const Lenia &) = delete;
  const char *name() const override { return "Lenia"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int N = 32;                 // Zellen je Flaechenkante (je 2x2 Pixel)
  static constexpr int CELLS = 6 * N * N;
#ifndef LENIA_R
#define LENIA_R 4.5f
#endif
  static constexpr float kRadius = LENIA_R;    // Kernradius in Zellen
  static constexpr uint32_t kStepMs = 50;      // 20 Schritte/s
  float mu = 0.10f, sigma = 0.012f, dt = 0.10f;  // Wachstumsfunktion und Zeitschritt

  void step();
  void reseed(int blobs);
  uint16_t *a_ = nullptr, *b_ = nullptr;  // Zustand 0..65535 = 0..1, im gemeinsamen Arbeitsspeicher
  float *invnorm_ = nullptr;
  SurfaceGraph graph;
  uint8_t kern_[256];
  int16_t growth_[1024];  // dt * Wachstum, skaliert auf 65535
  bool ensure();
  void rebuild_growth();  // nach Aenderung von mu, sigma, dt aufrufen
  float mean();

 private:
  uint32_t rbits();
  float rnd();
  PanelMap pm_[6];
  uint32_t rng_;
  uint32_t acc_ms_ = 0, t_ms_ = 0, since_seed_ms_ = 0, step_count_ = 0;
  bool flip_ = false;  // welcher Teil des Arbeitsspeichers gerade der aktuelle Zustand ist
  struct Pal { uint8_t c[256][3]; } pal_;
};

// ------------------------------------------------------------------- Kuramoto
class Kuramoto : public Animation {
 public:
  explicit Kuramoto(const CubeLayout &layout, uint32_t seed = 1);
  ~Kuramoto();
  Kuramoto(const Kuramoto &) = delete;
  Kuramoto &operator=(const Kuramoto &) = delete;
  const char *name() const override { return "Kuramoto"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int N = 32;
  static constexpr int CELLS = 6 * N * N;
  static constexpr float kRadius = 3.2f;
  static constexpr uint32_t kStepMs = 33;
  float coupling = 3.0f, alpha = 0.85f, dtime = 0.10f, spread = 0.02f;  // Kopplung, Phasenverzoegerung (rad), Zeitschritt

  void step();
  void reseed();
  uint16_t *th_ = nullptr, *tn_ = nullptr;  // Phase, 65536 = eine Umdrehung, im gemeinsamen Arbeitsspeicher
  int16_t *om_ = nullptr;                   // Eigenfrequenz je Zelle (Phasenschritte je Simulationsschritt)
  float *fac_ = nullptr;                    // Kopplung / Gewichtssumme je Zelle
  SurfaceGraph graph;
  float sin_[1024], wtab_[256];
  uint16_t alpha16_ = 0;
  bool ensure();
  void rebuild_factors();  // nach Aenderung von coupling, alpha, dtime aufrufen
  float order();           // globaler Ordnungsparameter 0..1 (0 = voellig unsynchron)

 private:
  uint32_t rbits();
  float rnd();
  PanelMap pm_[6];
  uint32_t rng_;
  uint32_t acc_ms_ = 0, t_ms_ = 0, reseed_ms_ = 0;
  bool flip_ = false;
  struct Pal { uint8_t c[256][3]; } pal_;
};

}  // namespace cube
