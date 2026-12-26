#include "alarm.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cube {

namespace {

AlarmEntry clean(AlarmEntry a) {
  a.h = std::max(0, std::min(23, a.h));
  a.m = std::max(0, std::min(59, a.m));
  a.days &= 127;
  return a;
}

SandCfg clean(SandCfg s) {
  if (s.mode < 0 || s.mode > 2) s.mode = 0;
  s.default_s = std::max(5, std::min(5940, s.default_s));
  return s;
}

}  // namespace

AlarmHub &alarm_hub() {
  static AlarmHub h;
  return h;
}

std::string AlarmHub::text_locked() const {
  std::string s;
  char b[96];
  for (int i = 0; i < kMax; i++) {
    std::snprintf(b, sizeof b, "wecker%d=%d,%d,%d,%d\n", i, al_[i].on ? 1 : 0, al_[i].h, al_[i].m, al_[i].days);
    s += b;
  }
  std::snprintf(b, sizeof b, "sand_modus=%d\nsand_dauer=%d\n", sand_.mode, sand_.default_s);
  s += b;
  return s;
}

std::string AlarmHub::serialize() const { std::lock_guard<std::mutex> g(mu_); return text_locked(); }

void AlarmHub::parse(const std::string &text) {
  AlarmEntry al[kMax];
  SandCfg sd;
  size_t p = 0;
  while (p < text.size()) {
    size_t e = text.find('\n', p);
    if (e == std::string::npos) e = text.size();
    const std::string line = text.substr(p, e - p);
    p = e + 1;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k.size() == 7 && k.compare(0, 6, "wecker") == 0 && k[6] >= '0' && k[6] < '0' + kMax) {
      int on = 0, h = 7, m = 0, d = 0;
      if (std::sscanf(v.c_str(), "%d,%d,%d,%d", &on, &h, &m, &d) == 4) {
        AlarmEntry a;
        a.on = on != 0; a.h = h; a.m = m; a.days = d;
        al[k[6] - '0'] = clean(a);
      }
    } else if (k == "sand_modus") sd.mode = std::atoi(v.c_str());
    else if (k == "sand_dauer") sd.default_s = std::atoi(v.c_str());
  }
  std::lock_guard<std::mutex> g(mu_);
  for (int i = 0; i < kMax; i++) al_[i] = al[i];
  sand_ = clean(sd);
  gen_++;
}

bool AlarmHub::open(const std::string &path, const std::string &owner_like) {
  fd_ = ::open(path.c_str(), O_RDWR | O_CREAT, 0644);
  if (fd_ < 0) return false;
  struct stat st;
  if (!owner_like.empty() && stat(owner_like.c_str(), &st) == 0) (void)!fchown(fd_, st.st_uid, st.st_gid);
  std::string text;
  char buf[512];
  ssize_t n;
  off_t off = 0;
  while ((n = pread(fd_, buf, sizeof buf, off)) > 0) { text.append(buf, (size_t)n); off += n; if (text.size() > 8192) break; }
  parse(text);
  return true;
}

void AlarmHub::save_locked() {
  gen_++;
  if (fd_ < 0) return;
  const std::string t = text_locked();
  if (pwrite(fd_, t.data(), t.size(), 0) == (ssize_t)t.size()) (void)!ftruncate(fd_, (off_t)t.size());
}

// ------------------------------------------------------------------- Timer

bool AlarmHub::timer_start(double seconds, int view) {
  if (!(seconds >= 1.0 && seconds <= kMaxTimer)) return false;
  std::lock_guard<std::mutex> g(mu_);
  t_active_ = true; t_running_ = true;
  t_total_ = t_left_ = std::floor(seconds + 0.5);
  t_view_ = view == 1 ? 1 : 0;
  t_id_++;
  ev_.started = true; ev_.view = t_view_;
  gen_++;
  return true;
}

void AlarmHub::timer_pause() {
  std::lock_guard<std::mutex> g(mu_);
  if (t_active_ && t_running_) { t_running_ = false; gen_++; }
}

void AlarmHub::timer_resume() {
  std::lock_guard<std::mutex> g(mu_);
  if (t_active_ && !t_running_) { t_running_ = true; gen_++; }
}

void AlarmHub::timer_stop() {
  std::lock_guard<std::mutex> g(mu_);
  if (t_active_) { t_active_ = false; t_running_ = false; ev_.ended = true; gen_++; }
}

void AlarmHub::timer_add(double seconds) {
  std::lock_guard<std::mutex> g(mu_);
  if (!t_active_) return;
  t_left_ = std::max(1.0, std::min(kMaxTimer, t_left_ + seconds));
  t_total_ = std::max(t_total_, t_left_);   // die Sanduhr bleibt voll genug, wenn man Zeit zugibt
  gen_++;
}

TimerSnap AlarmHub::timer() const {
  std::lock_guard<std::mutex> g(mu_);
  TimerSnap s;
  s.active = t_active_; s.running = t_running_;
  s.total_s = t_total_; s.left_s = t_left_; s.view = t_view_; s.id = t_id_;
  return s;
}

// ------------------------------------------------------------------- Wecker, Sand

AlarmEntry AlarmHub::alarm(int i) const {
  std::lock_guard<std::mutex> g(mu_);
  return (i >= 0 && i < kMax) ? al_[i] : AlarmEntry();
}

bool AlarmHub::set_alarm(int i, const AlarmEntry &a) {
  if (i < 0 || i >= kMax || a.h < 0 || a.h > 23 || a.m < 0 || a.m > 59) return false;
  std::lock_guard<std::mutex> g(mu_);
  al_[i] = clean(a);
  save_locked();
  return true;
}

void AlarmHub::clear_alarm(int i) {
  if (i < 0 || i >= kMax) return;
  std::lock_guard<std::mutex> g(mu_);
  al_[i] = AlarmEntry();
  save_locked();
}

SandCfg AlarmHub::sand() const { std::lock_guard<std::mutex> g(mu_); return sand_; }

void AlarmHub::set_sand(const SandCfg &s) {
  std::lock_guard<std::mutex> g(mu_);
  sand_ = clean(s);
  save_locked();
}

// ------------------------------------------------------------------- Klingeln

RingSnap AlarmHub::ring() const {
  std::lock_guard<std::mutex> g(mu_);
  RingSnap r;
  r.on = r_on_; r.kind = r_kind_; r.idx = r_idx_; r.h = r_h_; r.m = r_m_; r.since_s = r_since_;
  return r;
}

double AlarmHub::snooze_left_s() const { std::lock_guard<std::mutex> g(mu_); return snooze_left_; }

uint32_t AlarmHub::gen() const { std::lock_guard<std::mutex> g(mu_); return gen_; }

void AlarmHub::dismiss() {
  std::lock_guard<std::mutex> g(mu_);
  if (r_on_ && r_kind_ == 1) ev_.ended = true;
  r_on_ = false;
  r_since_ = 0;
  snooze_left_ = 0;
  gen_++;
}

void AlarmHub::snooze(int minutes) {
  std::lock_guard<std::mutex> g(mu_);
  if (!r_on_) return;
  minutes = std::max(1, std::min(60, minutes));
  snooze_left_ = minutes * 60.0;
  snooze_kind_ = r_kind_; snooze_idx_ = r_idx_; snooze_h_ = r_h_; snooze_m_ = r_m_;
  if (r_kind_ == 1) ev_.ended = true;
  r_on_ = false;
  r_since_ = 0;
  gen_++;
}

AlarmEvents AlarmHub::poll_events() {
  std::lock_guard<std::mutex> g(mu_);
  AlarmEvents e = ev_;
  ev_ = AlarmEvents();
  return e;
}

void AlarmHub::tick(double dt, double clock_s, int wd) {
  std::lock_guard<std::mutex> g(mu_);
  if (dt < 0) dt = 0;
  auto ring_on = [&](int kind, int idx, int h, int m) {
    r_on_ = true; r_kind_ = kind; r_idx_ = idx; r_h_ = h; r_m_ = m; r_since_ = 0;
    snooze_left_ = 0;
    gen_++;
  };
  // Timer
  if (t_active_ && t_running_) {
    t_left_ -= dt;
    if (t_left_ <= 0) {
      t_left_ = 0;
      t_active_ = false; t_running_ = false;
      ring_on(1, -1, 0, 0);
    }
  }
  // Schlummern
  if (snooze_left_ > 0) {
    snooze_left_ -= dt;
    if (snooze_left_ <= 0) { snooze_left_ = 0; ring_on(snooze_kind_, snooze_idx_, snooze_h_, snooze_m_); }
  }
  // Klingeldauer
  if (r_on_) {
    r_since_ += dt;
    if (r_since_ >= kRingMax_s) {
      if (r_kind_ == 1) ev_.ended = true;
      r_on_ = false; r_since_ = 0;
      gen_++;
    }
  }
  // Wecker: bei jedem Minutenwechsel pruefen (nach einem kleinen Zeitsprung vorwaerts auch die uebersprungenen Minuten)
  const long minute = ((long)std::floor(clock_s / 60.0)) % 1440;
  if (last_minute_ < 0) { last_minute_ = minute; return; }
  if (minute == last_minute_) return;
  long diff = (minute - last_minute_ + 1440) % 1440;
  if (diff > 5) diff = 1;
  bool saved = false;
  for (long k = diff - 1; k >= 0; k--) {
    const long mm = ((minute - k) + 1440) % 1440;
    for (int i = 0; i < kMax; i++) {
      AlarmEntry &a = al_[i];
      if (!a.on || a.h * 60 + a.m != mm) continue;
      if (a.days != 0 && !((a.days >> (((wd % 7) + 7) % 7)) & 1)) continue;
      ring_on(2, i, a.h, a.m);
      if (a.days == 0) { a.on = false; saved = true; }
    }
  }
  last_minute_ = minute;
  if (saved) save_locked();
}

}  // namespace cube
