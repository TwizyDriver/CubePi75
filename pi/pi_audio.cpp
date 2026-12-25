#include "pi_audio.h"

#include <arpa/inet.h>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace piaudio {

using Clock = std::chrono::steady_clock;

bool UdpAudio::start(int port, int delay_ms, std::string &err) {
  stop();
  fd_ = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd_ < 0) { err = "Socket: " + std::string(strerror(errno)); return false; }
  int rb = 1 << 18;
  setsockopt(fd_, SOL_SOCKET, SO_RCVBUF, &rb, sizeof rb);
  struct timeval tv {0, 200000};
  setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  sockaddr_in a {};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  a.sin_port = htons((uint16_t)port);
  if (bind(fd_, (sockaddr *)&a, sizeof a) != 0) {
    err = "UDP-Port " + std::to_string(port) + ": " + strerror(errno);
    close(fd_);
    fd_ = -1;
    return false;
  }
  delay_ms_ = delay_ms < 0 ? 0 : (delay_ms > 1000 ? 1000 : delay_ms);
  run_ = true;
  th_ = std::thread([this] { loop(); });
  return true;
}

void UdpAudio::stop() {
  run_ = false;
  if (th_.joinable()) th_.join();
  if (fd_ >= 0) { close(fd_); fd_ = -1; }
}

void UdpAudio::loop() {
  uint8_t buf[2048];
  while (run_) {
    const ssize_t n = recv(fd_, buf, sizeof buf, 0);
    if (n < 0) continue;  // Zeitueberschreitung oder Signal
    if (n < 6 || memcmp(buf, "AUD1", 4) != 0) continue;  // fremde Pakete ignorieren
    const size_t ns = ((size_t)n - 4) / 2;
    Pkt p;
    p.t = Clock::now();
    p.s.resize(ns);
    for (size_t i = 0; i < ns; i++) p.s[i] = (int16_t)(buf[4 + 2 * i] | (buf[5 + 2 * i] << 8));  // little endian, unabhaengig von der Ausrichtung
    last_rx_ns_ = std::chrono::duration_cast<std::chrono::nanoseconds>(p.t.time_since_epoch()).count();
    packets_++;
    if (!enabled_) continue;
    std::lock_guard<std::mutex> g(mu_);
    queued_ += ns;
    q_.push_back(std::move(p));
    while (queued_ > 32000 && !q_.empty()) { queued_ -= q_.front().s.size(); q_.pop_front(); }  // hoechstens 2 s vorhalten
  }
}

int UdpAudio::state() const {
  if (!enabled_) return 0;
  const long long t = last_rx_ns_;
  if (t == 0) return 1;
  const long long now = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
  return (now - t) < 1000000000LL ? 2 : 1;
}

void UdpAudio::fill(cube::Inputs &in) {
  std::vector<Pkt> due;
  {
    std::lock_guard<std::mutex> g(mu_);
    if (!enabled_) { q_.clear(); queued_ = 0; }
    const auto limit = Clock::now() - std::chrono::milliseconds(delay_ms_);
    while (!q_.empty() && q_.front().t <= limit) {
      queued_ -= q_.front().s.size();
      due.push_back(std::move(q_.front()));
      q_.pop_front();
    }
  }
  for (const Pkt &p : due) an_.push(p.s.data(), (int)p.s.size());
  if (state() == 2) {
    an_.fill(in);
  } else {  // kein Ton: ruhig
    for (int b = 0; b < cube::AudioAnalyzer::BANDS; b++) in.bands[b] = 0;
    in.level = 0;
    in.beat_id = an_.beats();
  }
}

}  // namespace piaudio
