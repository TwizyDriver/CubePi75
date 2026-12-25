// Tonempfang per UDP: Ein Rechner im Netz (Windows-Skript tools/cube_audio.py) schickt den Ton, der gerade aus seinen Lautsprechern kommt,
// als 16-kHz-Mono-Samples an den Pi. Die vorhandene Analyse (AudioAnalyzer) macht daraus Lautstaerke, 16 Frequenzbaender und Beat fuer die Animationen.
// Paket: 4 Byte "AUD1", danach int16 little-endian Samples (16 kHz, mono), hoechstens 1400 Byte je Paket.
#pragma once
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "audio.h"

namespace piaudio {

class UdpAudio {
 public:
  UdpAudio() {}
  ~UdpAudio() { stop(); }
  UdpAudio(const UdpAudio &) = delete;
  UdpAudio &operator=(const UdpAudio &) = delete;

  bool start(int port, int delay_ms, std::string &err);
  void stop();
  bool running() const { return fd_ >= 0; }

  // Einmal je Bild in der Hauptschleife: faellige Pakete in die Analyse schieben und die Eingaben fuellen.
  // Ohne Strom (oder ausgeschaltet) bleiben Baender und Lautstaerke 0.
  void fill(cube::Inputs &in);

  void set_enabled(bool on) { enabled_ = on; }
  bool enabled() const { return enabled_; }
  // 0 ausgeschaltet, 1 wartet auf Ton, 2 empfaengt
  int state() const;
  int analyses() const { return an_.analyses(); }
  long packets() const { return packets_; }

 private:
  void loop();
  struct Pkt { std::chrono::steady_clock::time_point t; std::vector<int16_t> s; };
  int fd_ = -1;
  int delay_ms_ = 0;
  std::thread th_;
  std::atomic<bool> run_{false}, enabled_{true};
  std::atomic<long> packets_{0};
  std::atomic<long long> last_rx_ns_{0};  // steady_clock seit Epoche; 0 = noch nie
  std::mutex mu_;
  std::deque<Pkt> q_;
  size_t queued_ = 0;
  cube::AudioAnalyzer an_;
};

}  // namespace piaudio
