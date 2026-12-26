#include "netweather.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "livecfg.h"
#include "minijson.h"

namespace cube {

int wmo_to_scene(int c) {
  if (c == 0 || c == 1) return 0;                       // klar, ueberwiegend klar
  if (c == 2 || c == 3) return 1;                       // teils bewoelkt, bedeckt
  if (c == 45 || c == 48) return 5;                     // Nebel
  if (c >= 95 && c <= 99) return 4;                     // Gewitter
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return 3;   // Schnee, Schneeschauer
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return 2; // Niesel, Regen, Schauer, gefrierender Regen
  return 1;
}

const char *compass8(int deg) {
  static const char *const n[8] = {"N", "NO", "O", "SO", "S", "SW", "W", "NW"};
  int d = deg % 360;
  if (d < 0) d += 360;
  return n[((d * 2 + 45) / 90) % 8];
}

std::string url_encode(const std::string &s) {
  std::string o;
  char b[4];
  for (unsigned char c : s) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else { std::snprintf(b, sizeof b, "%%%02X", c); o += b; }
  }
  return o;
}

std::string forecast_url(double lat, double lon) {
  char b[400];
  std::snprintf(b, sizeof b,
                "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
                "&current=temperature_2m,weather_code,wind_speed_10m,wind_direction_10m"
                "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
                "&timezone=auto&forecast_days=2&wind_speed_unit=kmh",
                lat, lon);
  return b;
}

std::string geocode_url(const std::string &q) {
  return "https://geocoding-api.open-meteo.com/v1/search?count=8&language=de&format=json&name=" + url_encode(q);
}

std::string Place::label() const {
  std::string s = name;
  if (!region.empty() && region != name) s += ", " + region;
  if (!country.empty()) s += ", " + country;
  return s;
}

static std::string api_error(const mj::Value &v) {
  const mj::Value *e = v.get("error");
  if (e && e->type == mj::Value::Bool && e->b) {
    const mj::Value *r = v.get("reason");
    return r ? r->text("Fehler beim Wetterdienst") : "Fehler beim Wetterdienst";
  }
  return "";
}

bool parse_forecast(const std::string &json, WeatherData &out, std::string &err) {
  mj::Value v;
  if (!mj::parse(json, v) || v.type != mj::Value::Obj) { err = "Antwort des Wetterdienstes nicht lesbar"; return false; }
  const std::string ae = api_error(v);
  if (!ae.empty()) { err = ae; return false; }
  const mj::Value *t = v.path("current.temperature_2m");
  const mj::Value *wc = v.path("current.weather_code");
  if (!t || t->type != mj::Value::Num || !wc || wc->type != mj::Value::Num) { err = "Antwort enthaelt keine aktuellen Werte"; return false; }
  WeatherData d;
  d.temp = (float)t->num;
  d.wmo = (int)wc->num;
  d.scene = wmo_to_scene(d.wmo);
  const mj::Value *ws = v.path("current.wind_speed_10m"), *wd = v.path("current.wind_direction_10m");
  d.wind_kmh = ws ? (float)ws->number(0) : 0.0f;
  d.wind_deg = wd ? (int)std::lround(wd->number(0)) : 0;
  auto first = [&](const char *key) -> const mj::Value * {
    const mj::Value *a = v.path(key);
    return (a && a->type == mj::Value::Arr && !a->arr.empty() && a->arr[0].type == mj::Value::Num) ? &a->arr[0] : nullptr;
  };
  const mj::Value *mx = first("daily.temperature_2m_max"), *mn = first("daily.temperature_2m_min"), *pr = first("daily.precipitation_probability_max");
  d.tmax = mx ? (float)mx->num : d.temp;
  d.tmin = mn ? (float)mn->num : d.temp;
  d.rain_pct = pr ? (int)std::lround(pr->num) : -1;
  // morgen: zweiter Eintrag der Tageslisten (Wetterlage, Tief, Hoch muessen da sein)
  auto second = [&](const char *key) -> const mj::Value * {
    const mj::Value *a = v.path(key);
    return (a && a->type == mj::Value::Arr && a->arr.size() >= 2 && a->arr[1].type == mj::Value::Num) ? &a->arr[1] : nullptr;
  };
  const mj::Value *tc = second("daily.weather_code"), *tx = second("daily.temperature_2m_max"), *tn = second("daily.temperature_2m_min"), *tp = second("daily.precipitation_probability_max");
  if (tc && tx && tn) {
    d.tom_ok = true;
    d.wmo_t = (int)tc->num;
    d.scene_t = wmo_to_scene(d.wmo_t);
    d.tmax_t = (float)tx->num;
    d.tmin_t = (float)tn->num;
    d.rain_t = tp ? (int)std::lround(tp->num) : -1;
  }
  d.ok = true;
  out = d;
  return true;
}

bool parse_places(const std::string &json, const std::string &query, std::vector<Place> &out, std::string &err) {
  out.clear();
  mj::Value v;
  if (!mj::parse(json, v) || v.type != mj::Value::Obj) { err = "Antwort der Ortssuche nicht lesbar"; return false; }
  const std::string ae = api_error(v);
  if (!ae.empty()) { err = ae; return false; }
  const mj::Value *r = v.get("results");
  if (!r || r->type != mj::Value::Arr) return true;   // nichts gefunden
  bool digits = !query.empty();
  for (char c : query) if (c < '0' || c > '9') digits = false;
  for (const mj::Value &e : r->arr) {
    if (e.type != mj::Value::Obj) continue;
    const mj::Value *la = e.get("latitude"), *lo = e.get("longitude"), *nm = e.get("name");
    if (!la || !lo || !nm || la->type != mj::Value::Num || lo->type != mj::Value::Num) continue;
    Place p;
    p.name = nm->text();
    p.lat = la->num;
    p.lon = lo->num;
    if (const mj::Value *x = e.get("admin1")) p.region = x->text();
    if (const mj::Value *x = e.get("country")) p.country = x->text();
    if (const mj::Value *x = e.get("postcodes")) {
      if (x->type == mj::Value::Arr && !x->arr.empty()) {
        p.postcode = x->arr[0].text();
        if (digits) for (const mj::Value &pc : x->arr) if (pc.text().compare(0, query.size(), query) == 0) { p.postcode = pc.text(); break; }
      }
    }
    if (!p.name.empty()) out.push_back(p);
  }
  return true;
}

bool curl_fetch(const std::string &url, std::string &body, std::string &err) {
  body.clear();
  int po[2], pe[2];
  if (pipe(po) != 0) { err = "Pipe nicht moeglich"; return false; }
  if (pipe(pe) != 0) { close(po[0]); close(po[1]); err = "Pipe nicht moeglich"; return false; }
  const pid_t pid = fork();
  if (pid < 0) { close(po[0]); close(po[1]); close(pe[0]); close(pe[1]); err = "Prozess nicht startbar"; return false; }
  if (pid == 0) {
    dup2(po[1], 1);
    dup2(pe[1], 2);
    close(po[0]); close(po[1]); close(pe[0]); close(pe[1]);
    const int dn = open("/dev/null", O_RDONLY);
    if (dn >= 0) dup2(dn, 0);
    execlp("curl", "curl", "-sS", "-f", "--max-time", "18", "--connect-timeout", "8", "-A", "CubePi75", "--", url.c_str(), (char *)nullptr);
    _exit(127);
  }
  close(po[1]);
  close(pe[1]);
  std::string errtxt;
  const auto t0 = std::chrono::steady_clock::now();
  bool o_open = true, e_open = true, timeout = false;
  char buf[4096];
  while (o_open || e_open) {
    pollfd fds[2] = {{po[0], POLLIN, 0}, {pe[0], POLLIN, 0}};
    int n = 0;
    pollfd *pf[2] = {nullptr, nullptr};
    pollfd use[2];
    if (o_open) { use[n] = fds[0]; pf[0] = &use[n]; n++; }
    if (e_open) { use[n] = fds[1]; pf[1] = &use[n]; n++; }
    const int left = 22000 - (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    if (left <= 0) { timeout = true; break; }
    const int r = poll(use, (nfds_t)n, left);
    if (r < 0) break;
    if (r == 0) { timeout = true; break; }
    if (pf[0] && (pf[0]->revents & (POLLIN | POLLHUP | POLLERR))) {
      const ssize_t k = read(po[0], buf, sizeof buf);
      if (k > 0) { body.append(buf, (size_t)k); if (body.size() > 262144) { timeout = true; break; } }
      else o_open = false;
    }
    if (pf[1] && (pf[1]->revents & (POLLIN | POLLHUP | POLLERR))) {
      const ssize_t k = read(pe[0], buf, sizeof buf);
      if (k > 0) { if (errtxt.size() < 400) errtxt.append(buf, (size_t)k); }
      else e_open = false;
    }
  }
  close(po[0]);
  close(pe[0]);
  if (timeout) kill(pid, SIGKILL);   // nur der selbst gestartete curl
  int st = 0;
  waitpid(pid, &st, 0);
  if (timeout) { err = "Zeitueberschreitung beim Abruf"; return false; }
  if (WIFEXITED(st) && WEXITSTATUS(st) == 127) { err = "curl fehlt (sudo apt install curl)"; return false; }
  if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0)) {
    while (!errtxt.empty() && (errtxt.back() == '\n' || errtxt.back() == '\r')) errtxt.pop_back();
    err = errtxt.empty() ? "Abruf fehlgeschlagen" : errtxt;
    return false;
  }
  return true;
}

// ------------------------------------------------------------------- WeatherFeed

static int64_t now_unix() { return (int64_t)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

bool WeatherFeed::fetch_once(std::string &err) {
  const WeatherCfg c = live_cfg().weather();
  if (!c.has_place) { err = "Kein Ort eingestellt"; return false; }
  std::string body;
  WeatherData d;
  const bool ok = fetch_(forecast_url(c.lat, c.lon), body, err) && parse_forecast(body, d, err);
  std::lock_guard<std::mutex> g(mu_);
  last_try_ = now_unix();
  if (ok) { d.fetched = last_try_; d_ = d; err_.clear(); }
  else err_ = err;
  return ok;
}

bool WeatherFeed::search(const std::string &query, std::vector<Place> &out, std::string &err) {
  out.clear();
  std::string q = query;
  while (!q.empty() && q.front() == ' ') q.erase(q.begin());
  while (!q.empty() && q.back() == ' ') q.pop_back();
  if (q.size() < 2) { err = "Mindestens zwei Zeichen eingeben"; return false; }
  if (q.size() > 60) q.resize(60);
  std::string body;
  if (!fetch_(geocode_url(q), body, err)) return false;
  return parse_places(body, q, out, err);
}

WeatherData WeatherFeed::data() const {
  std::lock_guard<std::mutex> g(mu_);
  WeatherData d = d_;
  if (d.ok && now_unix() - d.fetched > kMaxAgeS) d.ok = false;   // veraltete Werte nicht anzeigen
  return d;
}

std::string WeatherFeed::last_error() const { std::lock_guard<std::mutex> g(mu_); return err_; }
int64_t WeatherFeed::last_try() const { std::lock_guard<std::mutex> g(mu_); return last_try_; }

void WeatherFeed::fill(Inputs &in) const {
  const WeatherData d = data();
  in.weather_place = live_cfg().weather().has_place;
  in.weather_ok = d.ok;
  if (!d.ok) return;
  in.temp_out = d.temp;
  in.weather = d.scene;
  in.temp_min = d.tmin;
  in.temp_max = d.tmax;
  in.rain_pct = d.rain_pct;
  in.wind_kmh = d.wind_kmh;
  in.wind_deg = d.wind_deg;
  in.tom_ok = d.tom_ok;
  in.tom_scene = d.scene_t;
  in.tom_min = d.tmin_t;
  in.tom_max = d.tmax_t;
  in.tom_rain = d.rain_t;
}

void WeatherFeed::refresh_now() {
  { std::lock_guard<std::mutex> g(mu_); kick_ = true; }
  cv_.notify_all();
}

void WeatherFeed::start() {
  if (started_) return;
  started_ = true;
  stop_ = false;
  th_ = std::thread([this] { loop(); });
}

void WeatherFeed::stop() {
  if (!started_) return;
  { std::lock_guard<std::mutex> g(mu_); stop_ = true; }
  cv_.notify_all();
  if (th_.joinable()) th_.join();
  started_ = false;
}

void WeatherFeed::loop() {
  double seen_lat = 999, seen_lon = 999;   // zuletzt abgerufener Ort
  int64_t next = 0;
  for (;;) {
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait_for(lk, std::chrono::seconds(2), [this] { return stop_ || kick_; });
      if (stop_) return;
      if (kick_) { kick_ = false; next = 0; }
    }
    const WeatherCfg c = live_cfg().weather();
    if (!c.has_place) {
      std::lock_guard<std::mutex> lk(mu_);
      d_.ok = false;
      err_.clear();
      seen_lat = seen_lon = 999;
      continue;
    }
    if (c.lat != seen_lat || c.lon != seen_lon) {   // anderer Ort: gleich neu abrufen
      seen_lat = c.lat; seen_lon = c.lon;
      next = 0;
    }
    if (now_unix() < next) continue;
    std::string err;
    const bool ok = fetch_once(err);
    next = now_unix() + (ok ? (int64_t)c.refresh_min * 60 : 60);
  }
}

WeatherFeed &weather_feed() {
  static WeatherFeed f;
  return f;
}

}  // namespace cube
