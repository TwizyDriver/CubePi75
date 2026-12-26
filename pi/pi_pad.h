// Controller lesen: sucht unter /dev/input/event* Gamepads (Bluetooth oder USB) und liefert Tasten und Richtung an die Hauptschleife.
// Das Programm laeuft als root, deshalb ist kein Eintrag in Gruppen noetig. Ein Controller, der sich spaeter verbindet (Bluetooth nach dem Einschalten),
// wird beim naechsten Suchlauf (alle 2 s) gefunden; faellt er aus (Akku leer, ausgeschaltet), wird er wieder freigegeben.
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "pad.h"

namespace pad {

struct Snapshot {
  bool on = false;
  std::string name;
  uint32_t held = 0, press = 0;   // press: seit dem letzten snapshot() neu gedrueckt
  int dx = 0, dy = 0;
  uint32_t last_code = 0;         // zuletzt gedrueckte Taste (Linux-Code)
};

class Reader {
 public:
  ~Reader() { stop(); }
  void start() {
    if (run_.exchange(true)) return;
    th_ = std::thread([this] { loop(); });
  }
  void stop() {
    if (!run_.exchange(false)) return;
    if (th_.joinable()) th_.join();
  }
  Snapshot snapshot() {
    std::lock_guard<std::mutex> g(mu_);
    Snapshot s = snap_;
    snap_.press = 0;
    return s;
  }

 private:
  struct Dev { int fd; std::string path, name; cube::PadState st; };

  static bool bit(const unsigned long *a, int n) { return (a[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1; }

  // Gamepad: hat die Taste BTN_SOUTH (Standard) oder BTN_TRIGGER (aeltere Joysticks) und keine Buchstabentasten
  static bool is_gamepad(int fd) {
    unsigned long key[(KEY_MAX / (8 * sizeof(long))) + 1];
    std::memset(key, 0, sizeof key);
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof key), key) < 0) return false;
    if (bit(key, KEY_A) && bit(key, KEY_Z)) return false;   // Tastatur
    return bit(key, BTN_SOUTH) || bit(key, BTN_TRIGGER) || bit(key, BTN_DPAD_UP);
  }

  void scan(std::vector<Dev> &devs) {
    DIR *d = opendir("/dev/input");
    if (!d) return;
    while (dirent *e = readdir(d)) {
      if (std::strncmp(e->d_name, "event", 5) != 0) continue;
      const std::string path = std::string("/dev/input/") + e->d_name;
      bool have = false;
      for (const Dev &v : devs) if (v.path == path) have = true;
      if (have) continue;
      const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
      if (fd < 0) continue;
      if (!is_gamepad(fd)) { close(fd); continue; }
      Dev v;
      v.fd = fd;
      v.path = path;
      char nm[128] = "";
      if (ioctl(fd, EVIOCGNAME(sizeof nm), nm) >= 0) v.name = nm;
      for (int code = 0; code <= 1; code++) {   // Stick: Wertebereich der Achsen
        input_absinfo ai;
        if (ioctl(fd, EVIOCGABS(code), &ai) == 0) v.st.set_abs_range(code, ai.minimum, ai.maximum);
      }
      printf("Controller verbunden: %s (%s)\n", v.name.c_str(), path.c_str());
      fflush(stdout);
      devs.push_back(std::move(v));
    }
    closedir(d);
  }

  void publish(const std::vector<Dev> &devs) {
    Snapshot s;
    uint32_t held = 0;
    int dx = 0, dy = 0;
    for (const Dev &v : devs) {
      s.on = true;
      if (s.name.empty()) s.name = v.name;
      held |= v.st.held();
      if (!dx) dx = v.st.dx();
      if (!dy) dy = v.st.dy();
      if (v.st.last_code()) s.last_code = v.st.last_code();
    }
    s.held = held;
    s.dx = dx;
    s.dy = dy;
    std::lock_guard<std::mutex> g(mu_);
    snap_.on = s.on;
    snap_.name = s.name;
    snap_.held = s.held;
    snap_.dx = s.dx;
    snap_.dy = s.dy;
    if (s.last_code) snap_.last_code = s.last_code;
    snap_.press |= pending_press_;
    pending_press_ = 0;
  }

  void loop() {
    std::vector<Dev> devs;
    auto last_scan = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    while (run_.load()) {
      const auto now = std::chrono::steady_clock::now();
      if (now - last_scan >= std::chrono::seconds(2)) { last_scan = now; scan(devs); }
      if (devs.empty()) {
        publish(devs);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        continue;
      }
      std::vector<pollfd> pf(devs.size());
      for (size_t i = 0; i < devs.size(); i++) { pf[i].fd = devs[i].fd; pf[i].events = POLLIN; pf[i].revents = 0; }
      poll(pf.data(), pf.size(), 100);
      for (size_t i = devs.size(); i-- > 0;) {
        bool gone = (pf[i].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
        if (pf[i].revents & POLLIN) {
          input_event ev[32];
          for (;;) {
            const ssize_t n = read(devs[i].fd, ev, sizeof ev);
            if (n < 0) { if (errno != EAGAIN && errno != EINTR) gone = true; break; }
            if (n == 0) break;
            for (size_t k = 0; k < (size_t)n / sizeof(input_event); k++) devs[i].st.feed(ev[k].type, ev[k].code, ev[k].value);
          }
        }
        pending_press_ |= devs[i].st.take_press();
        if (gone) {
          printf("Controller getrennt: %s\n", devs[i].name.c_str());
          fflush(stdout);
          close(devs[i].fd);
          devs.erase(devs.begin() + (long)i);
        }
      }
      publish(devs);
    }
    for (Dev &v : devs) close(v.fd);
  }

  std::atomic<bool> run_{false};
  std::thread th_;
  std::mutex mu_;
  Snapshot snap_;
  uint32_t pending_press_ = 0;
};

}  // namespace pad
