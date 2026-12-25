#include "audio.h"

#include <cmath>

namespace cube {

namespace {
constexpr float kPi = 3.14159265358979f;
}

AudioAnalyzer::AudioAnalyzer() {
  for (int i = 0; i < N; i++) ring_[i] = 0;
  for (int i = 0; i < N; i++) win_[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * (i + 0.5f) / N);
  for (int i = 0; i < N / 2; i++) { cos_[i] = std::cos(2.0f * kPi * i / N); sin_[i] = -std::sin(2.0f * kPi * i / N); }
  for (int i = 0; i < N; i++) {
    int r = 0;
    for (int b = 0; b < 9; b++) if (i & (1 << b)) r |= 1 << (8 - b);
    rev_[i] = (uint16_t)r;
  }
  // 16 logarithmische Baender von 60 Hz bis 7 kHz; Bin = 31,25 Hz
  const float f0 = 60.0f, f1 = 7000.0f, binw = (float)kAudioRate / N;
  for (int b = 0; b < BANDS; b++) {
    float a = f0 * std::pow(f1 / f0, (float)b / BANDS), c = f0 * std::pow(f1 / f0, (float)(b + 1) / BANDS);
    int lo = (int)std::lround(a / binw), hi = (int)std::lround(c / binw);
    if (lo < 2) lo = 2;
    if (hi <= lo) hi = lo + 1;
    if (b > 0 && lo < hi_[b - 1]) lo = hi_[b - 1];
    if (hi <= lo) hi = lo + 1;
    if (hi > N / 2) hi = N / 2;
    lo_[b] = (uint8_t)lo; hi_[b] = (uint8_t)hi;
  }
}

void AudioAnalyzer::push(const int16_t *s, int n) {
  for (int i = 0; i < n; i++) {
    ring_[fill_] = s[i];
    fill_ = (fill_ + 1) % N;
    if (++since_ >= HOP) { since_ = 0; analyse(); }
  }
}

void AudioAnalyzer::analyse() {
  // Fenster anwenden, in Bitumkehr-Reihenfolge ablegen
  for (int i = 0; i < N; i++) {
    float x = ring_[(fill_ + i) % N] * (1.0f / 32768.0f) * win_[i];
    re_[rev_[i]] = x;
    im_[rev_[i]] = 0;
  }
  for (int len = 2; len <= N; len <<= 1) {
    int half = len >> 1, step = N / len;
    for (int i = 0; i < N; i += len)
      for (int j = 0; j < half; j++) {
        float wr = cos_[j * step], wi = sin_[j * step];
        float xr = re_[i + j + half] * wr - im_[i + j + half] * wi;
        float xi = re_[i + j + half] * wi + im_[i + j + half] * wr;
        re_[i + j + half] = re_[i + j] - xr; im_[i + j + half] = im_[i + j] - xi;
        re_[i + j] += xr; im_[i + j] += xi;
      }
  }
  float raw[BANDS], peak = 0, total = 0;
  for (int b = 0; b < BANDS; b++) {
    float s = 0;
    for (int k = lo_[b]; k < hi_[b]; k++) s += re_[k] * re_[k] + im_[k] * im_[k];
    s = std::sqrt(s / (float)(hi_[b] - lo_[b]));  // mittlere Amplitude im Band
    s *= 1.0f + 0.35f * b;                         // hoehere Baender sind natuerlich schwaecher: leicht anheben
    raw[b] = s;
    if (s > peak) peak = s;
    total += s;
  }
  // Verstaerkungsregelung: Hoechstwert folgt schnell nach oben, langsam (ca. 6 s) nach unten
  if (peak > agc_) agc_ += (peak - agc_) * 0.5f; else agc_ += (peak - agc_) * 0.0027f;
  if (agc_ < 0.004f) agc_ = 0.004f;  // Stille nicht aufblasen
  const float inv = 1.0f / agc_;
  for (int b = 0; b < BANDS; b++) {
    float v = raw[b] * inv;
    v = v > 1.0f ? 1.0f : v;
    v = std::sqrt(v);
    // Anstieg schnell, Abfall weich
    bands_[b] = v > bands_[b] ? bands_[b] + (v - bands_[b]) * 0.8f : bands_[b] + (v - bands_[b]) * 0.22f;
  }
  float lv = total / BANDS * inv * 2.0f;
  level_ += ((lv > 1 ? 1 : lv) - level_) * 0.3f;
  // Beat: Bassenergie (Baender 0..2) springt ueber ihren Mittelwert
  float bass = (raw[0] + raw[1] + raw[2]) * inv * (1.0f / 3.0f);
  since_beat_++;
  if (bass > bass_avg_ * 1.45f + 0.06f && bass > last_bass_ && since_beat_ * HOP * 1000 / kAudioRate >= 250 && agc_ > 0.006f) {
    beats_++;
    since_beat_ = 0;
  }
  bass_avg_ += (bass - bass_avg_) * 0.04f;
  last_bass_ = bass;
  analyses_++;
}

void AudioAnalyzer::fill(Inputs &in) const {
  for (int b = 0; b < BANDS; b++) in.bands[b] = bands_[b];
  in.level = level_;
  in.beat_id = beats_;
}

// ------------------------------------------------------------------ AudioSim

AudioSim::AudioSim(uint32_t seed) : rng_(seed * 2654435761U + 777U) { if (!rng_) rng_ = 1; }

void AudioSim::generate(int16_t *out, int n) {
  static const float notes[4] = {55.0f, 65.41f, 49.0f, 58.27f};  // A1, C2, G1, Bb1: Bassfolge
  const double dt = 1.0 / kAudioRate;
  const double beat_len = 60.0 / bpm;
  for (int i = 0; i < n; i++) {
    t_ += dt;
    double pos = t_ / beat_len * 4.0;  // Sechzehntel
    int step = (int)pos;
    if (step != last_step_) {
      last_step_ = step;
      int s16 = step & 15, bar = (step >> 4) & 3;
      if (s16 % 4 == 0) { kick_env_ = 1.0f; kick_ph_ = 0; }                  // Bassdrum auf jedem Schlag
      if (s16 % 4 == 2) hat_env_ = 0.8f;                                    // Hi-Hat auf Off-Beat
      if (s16 == 4 || s16 == 12) hat_env_ = 1.0f;                           // Snare-artig: Rauschen
      if (s16 % 2 == 1 && (s16 & 3) != 1) hat_env_ = 0.4f;
      if (s16 == 2 || s16 == 6 || s16 == 10 || s16 == 11 || s16 == 14) {      // Bass synkopiert
        bass_env_ = 1.0f; bass_f_ = notes[bar];
      }
      if (s16 % 2 == 0) {                                                   // Melodie: Akkordtoene wechseln
        mel_env_ = 0.9f;
        float root = notes[bar] * 4.0f;
        static const float ratio[3] = {1.0f, 1.189f, 1.498f};
        int sel = (s16 / 2 + bar) % 3;
        for (int k = 0; k < 3; k++) mel_f_[k] = root * ratio[(sel + k) % 3] * (k == 2 ? 2.0f : 1.0f);
      }
    }
    // Bassdrum: Sinus, Frequenz faellt 130 -> 45 Hz
    kick_env_ *= 0.99965f;
    float kf = 45.0f + 90.0f * kick_env_ * kick_env_ * kick_env_;
    kick_ph_ += kf * (float)dt;
    if (kick_ph_ > 1) kick_ph_ -= 1;
    float k = kick_env_ * std::sin(2.0f * kPi * kick_ph_) * 0.6f;
    // Bass: Saege gefiltert
    bass_env_ *= 0.9998f;
    bass_ph_ += bass_f_ * (float)dt;
    if (bass_ph_ > 1) bass_ph_ -= 1;
    float bs = (bass_ph_ * 2.0f - 1.0f);
    lp_ += (bs - lp_) * 0.15f;
    float bass = lp_ * bass_env_ * 0.35f;
    // Hi-Hat: Rauschen
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    float noise = ((int32_t)rng_ >> 16) * (1.0f / 32768.0f);
    hat_env_ *= 0.9985f;
    float hat = noise * hat_env_ * hat_env_ * 0.18f;
    // Melodie: drei Sinus
    mel_env_ *= 0.99985f;
    float mel = 0;
    for (int m = 0; m < 3; m++) {
      mel_ph_[m] += mel_f_[m] * (float)dt;
      if (mel_ph_[m] > 1) mel_ph_[m] -= 1;
      mel += std::sin(2.0f * kPi * mel_ph_[m]) * (m == 2 ? 0.6f : 1.0f);
    }
    mel *= mel_env_ * 0.08f;
    float v = k + bass + hat + mel;
    v = v > 1 ? 1 : (v < -1 ? -1 : v);
    out[i] = (int16_t)(v * 20000.0f);
  }
}

}  // namespace cube
