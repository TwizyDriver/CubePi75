#include "livecfg.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cube {

namespace {

std::string clean_text(const std::string &s) {
  std::string o;
  for (char c : s) {
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if ((unsigned char)c < 32) continue;
    o += c;
  }
  while (!o.empty() && o.back() == ' ') o.pop_back();
  if (o.size() > 80) {   // nicht mitten in einem UTF-8-Zeichen abschneiden
    o.resize(80);
    while (!o.empty() && ((unsigned char)o.back() & 0xC0) == 0x80) o.pop_back();
    if (!o.empty() && (unsigned char)o.back() >= 0xC0) o.pop_back();
  }
  return o;
}

}  // namespace

ClockCfg LiveCfg::sanitize(ClockCfg c) {
  c.pages &= (ClockCfg::kTime | ClockCfg::kDate | ClockCfg::kTemp);
  if (c.pages == 0) c.pages = ClockCfg::kTime;
  c.page_s = std::max(3, std::min(60, c.page_s));
  if (!(c.fx == 0 || c.fx == 3 || c.fx == 4 || c.fx == 5 || c.fx == 6 || c.fx == 10)) c.fx = 3;
  return c;
}

WeatherCfg LiveCfg::sanitize(WeatherCfg w) {
  w.place = clean_text(w.place);
  if (!(w.lat >= -90.0 && w.lat <= 90.0 && w.lon >= -180.0 && w.lon <= 180.0)) w.has_place = false;
  if (w.place.empty()) w.has_place = false;
  if (!w.has_place) { w.lat = w.lon = 0; if (w.place.empty()) w.place.clear(); }
  w.page_s = std::max(3, std::min(30, w.page_s));
  w.refresh_min = std::max(5, std::min(120, w.refresh_min));
  return w;
}

std::string LiveCfg::text_locked() const {
  char b[160];
  std::string s;
  s += "wetter_ort=" + w_.place + "\n";
  std::snprintf(b, sizeof b, "wetter_breite=%.5f\nwetter_laenge=%.5f\nwetter_ort_gesetzt=%d\n", w_.lat, w_.lon, w_.has_place ? 1 : 0);
  s += b;
  std::snprintf(b, sizeof b, "wetter_minmax=%d\nwetter_regen=%d\nwetter_wind=%d\nwetter_morgen=%d\nwetter_seite_s=%d\nwetter_abruf_min=%d\n", w_.minmax ? 1 : 0, w_.rain ? 1 : 0, w_.wind ? 1 : 0, w_.tomorrow ? 1 : 0, w_.page_s, w_.refresh_min);
  s += b;
  std::snprintf(b, sizeof b, "uhr_seiten=%d\nuhr_seite_s=%d\nuhr_uebergang=%d\n", c_.pages, c_.page_s, c_.fx);
  s += b;
  return s;
}

std::string LiveCfg::serialize() const { std::lock_guard<std::mutex> g(mu_); return text_locked(); }

void LiveCfg::parse(const std::string &text) {
  WeatherCfg w;
  ClockCfg c;
  size_t p = 0;
  while (p < text.size()) {
    size_t e = text.find('\n', p);
    if (e == std::string::npos) e = text.size();
    const std::string line = text.substr(p, e - p);
    p = e + 1;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    const double n = std::atof(v.c_str());
    if (k == "wetter_ort") w.place = v;
    else if (k == "wetter_breite") w.lat = n;
    else if (k == "wetter_laenge") w.lon = n;
    else if (k == "wetter_ort_gesetzt") w.has_place = n != 0;
    else if (k == "wetter_minmax") w.minmax = n != 0;
    else if (k == "wetter_regen") w.rain = n != 0;
    else if (k == "wetter_wind") w.wind = n != 0;
    else if (k == "wetter_morgen") w.tomorrow = n != 0;
    else if (k == "wetter_seite_s") w.page_s = (int)n;
    else if (k == "wetter_abruf_min") w.refresh_min = (int)n;
    else if (k == "uhr_seiten") c.pages = (int)n;
    else if (k == "uhr_seite_s") c.page_s = (int)n;
    else if (k == "uhr_uebergang") c.fx = (int)n;
  }
  std::lock_guard<std::mutex> g(mu_);
  w_ = sanitize(w);
  c_ = sanitize(c);
  gen_++;
}

bool LiveCfg::open(const std::string &path, const std::string &owner_like) {
  fd_ = ::open(path.c_str(), O_RDWR | O_CREAT, 0644);
  if (fd_ < 0) return false;
  struct stat st;
  if (!owner_like.empty() && stat(owner_like.c_str(), &st) == 0) (void)!fchown(fd_, st.st_uid, st.st_gid);   // gehoert dem Ordnerbesitzer, nicht root
  std::string text;
  char buf[512];
  ssize_t n;
  off_t off = 0;
  while ((n = pread(fd_, buf, sizeof buf, off)) > 0) { text.append(buf, (size_t)n); off += n; if (text.size() > 8192) break; }
  parse(text);
  return true;
}

WeatherCfg LiveCfg::weather() const { std::lock_guard<std::mutex> g(mu_); return w_; }
ClockCfg LiveCfg::clock() const { std::lock_guard<std::mutex> g(mu_); return c_; }
uint32_t LiveCfg::gen() const { std::lock_guard<std::mutex> g(mu_); return gen_; }

void LiveCfg::save_locked() {
  if (fd_ < 0) return;
  const std::string t = text_locked();
  if (pwrite(fd_, t.data(), t.size(), 0) == (ssize_t)t.size()) (void)!ftruncate(fd_, (off_t)t.size());
}

void LiveCfg::set_weather(const WeatherCfg &w) {
  std::lock_guard<std::mutex> g(mu_);
  w_ = sanitize(w);
  gen_++;
  save_locked();
}

void LiveCfg::set_clock(const ClockCfg &c) {
  std::lock_guard<std::mutex> g(mu_);
  c_ = sanitize(c);
  gen_++;
  save_locked();
}

LiveCfg &live_cfg() {
  static LiveCfg inst;
  return inst;
}

}  // namespace cube
