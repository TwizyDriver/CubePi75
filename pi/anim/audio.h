// Tonanalyse und simulierter Ton fuer die Musik-Anzeige. Reines C++17, ohne Hardware.
//   AudioAnalyzer: 16-kHz-Samples hinein, 16 Frequenzbaender (60 Hz..7 kHz, logarithmisch), Lautstaerke und Beat heraus.
//   AudioSim:      erzeugt Samples von 124 BPM (Bassdrum, Hi-Hat, Bass, Akkord-Melodie), solange kein Mikrofon angeschlossen ist.
#pragma once
#include <cstdint>

#include "anim.h"

namespace cube {

constexpr int kAudioRate = 16000;

class AudioAnalyzer {
 public:
  AudioAnalyzer();
  void push(const int16_t *s, int n);  // beliebig viele Samples, rechnet je 256 neue Samples eine Analyse (16 ms)
  void fill(Inputs &in) const;         // aktuelle Baender, Pegel, Beat-Zaehler in die Eingaben schreiben
  float band(int i) const { return bands_[i]; }
  float level() const { return level_; }
  uint32_t beats() const { return beats_; }
  int analyses() const { return analyses_; }

  static constexpr int N = 512, HOP = 256, BANDS = 16;

 private:
  void analyse();
  int16_t ring_[N];
  int fill_ = 0, since_ = 0;  // Schreibposition im Ring, neue Samples seit der letzten Analyse
  float win_[N];
  float cos_[N / 2], sin_[N / 2];
  uint16_t rev_[N];
  float re_[N], im_[N];
  uint8_t lo_[BANDS], hi_[BANDS];  // Binbereich je Band
  float bands_[BANDS] = {};
  float agc_ = 0.02f;              // gleitender Hoechstwert (Verstaerkungsregelung)
  float level_ = 0, bass_avg_ = 0, last_bass_ = 0;
  int since_beat_ = 100;
  uint32_t beats_ = 0;
  int analyses_ = 0;
};

class AudioSim {
 public:
  explicit AudioSim(uint32_t seed = 1);
  void generate(int16_t *out, int n);  // n Samples bei 16 kHz
  float bpm = 124.0f;

 private:
  uint32_t rng_;
  double t_ = 0;     // Sekunden
  float kick_ph_ = 0, bass_ph_ = 0, mel_ph_[3] = {0, 0, 0};
  float hat_env_ = 0;
  int last_step_ = -1;
  float kick_env_ = 0, bass_env_ = 0, mel_env_ = 0;
  float bass_f_ = 55, mel_f_[3] = {220, 277, 330};
  float lp_ = 0;
};

}  // namespace cube
