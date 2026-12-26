#include "liveweb.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "livecfg.h"
#include "webctl.h"

namespace cube {

namespace {

std::string url_dec(const std::string &s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o += ' ';
    else if (s[i] == '%' && i + 2 < s.size() + 0 && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
      o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else o += s[i];
  }
  return o;
}

bool qget(const std::string &q, const char *key, std::string &out) {
  const std::string k = std::string(key) + "=";
  size_t p = 0;
  while (p <= q.size()) {
    size_t e = q.find('&', p);
    if (e == std::string::npos) e = q.size();
    if (q.compare(p, k.size(), k) == 0) { out = url_dec(q.substr(p + k.size(), e - p - k.size())); return true; }
    p = e + 1;
  }
  return false;
}

bool qint(const std::string &q, const char *key, int &out) {
  std::string v;
  if (!qget(q, key, v) || v.empty()) return false;
  char *end = nullptr;
  const long n = strtol(v.c_str(), &end, 10);
  if (!end || *end != 0) return false;
  out = (int)n;
  return true;
}

bool qdouble(const std::string &q, const char *key, double &out) {
  std::string v;
  if (!qget(q, key, v) || v.empty()) return false;
  char *end = nullptr;
  const double n = strtod(v.c_str(), &end);
  if (!end || *end != 0 || !std::isfinite(n)) return false;
  out = n;
  return true;
}

void err(LiveReply &r, int status, const std::string &msg) {
  r.status = status;
  r.body = "{\"error\":\"" + json_escape(msg.c_str()) + "\"}";
}

std::string num(double v) {
  char b[40];
  std::snprintf(b, sizeof b, "%.5g", v);
  return b;
}

std::string status_json(WeatherFeed &feed) {
  const WeatherCfg w = live_cfg().weather();
  const ClockCfg c = live_cfg().clock();
  const WeatherData d = feed.data();
  char b[96];
  std::string s = "{\"weather\":{\"has_place\":" + std::string(w.has_place ? "true" : "false");
  s += ",\"place\":\"" + json_escape(w.place.c_str()) + "\"";
  std::snprintf(b, sizeof b, ",\"lat\":%.5f,\"lon\":%.5f", w.lat, w.lon);
  s += b;
  std::snprintf(b, sizeof b, ",\"minmax\":%d,\"rain\":%d,\"wind\":%d,\"tomorrow\":%d,\"wpage\":%d,\"refresh\":%d", w.minmax ? 1 : 0, w.rain ? 1 : 0, w.wind ? 1 : 0, w.tomorrow ? 1 : 0, w.page_s, w.refresh_min);
  s += b;
  s += std::string(",\"ok\":") + (d.ok ? "true" : "false");
  if (d.ok) {
    const int64_t now = (int64_t)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    s += ",\"temp\":" + num(d.temp) + ",\"tmin\":" + num(d.tmin) + ",\"tmax\":" + num(d.tmax) + ",\"rain_pct\":" + std::to_string(d.rain_pct);
    if (d.tom_ok) s += ",\"tom\":{\"tmin\":" + num(d.tmin_t) + ",\"tmax\":" + num(d.tmax_t) + ",\"rain_pct\":" + std::to_string(d.rain_t) + ",\"scene\":" + std::to_string(d.scene_t) + "}";
    s += ",\"wind_kmh\":" + num(d.wind_kmh) + ",\"wind_deg\":" + std::to_string(d.wind_deg) + ",\"wind_dir\":\"" + compass8(d.wind_deg) + "\"";
    s += ",\"scene\":" + std::to_string(d.scene) + ",\"wmo\":" + std::to_string(d.wmo) + ",\"age_s\":" + std::to_string(std::max<int64_t>(0, now - d.fetched));
  }
  s += ",\"error\":\"" + json_escape(feed.last_error().c_str()) + "\"}";
  std::snprintf(b, sizeof b, ",\"clock\":{\"pages\":%d,\"cpage\":%d,\"fx\":%d}}", c.pages, c.page_s, c.fx);
  s += b;
  return s;
}

}  // namespace

bool live_handle_api(WeatherFeed &feed, const std::string &method, const std::string &path, const std::string &query, LiveReply &r) {
  if (path != "/api/live" && path.rfind("/api/live/", 0) != 0) return false;
  r = LiveReply();
  const bool post = method == "POST" || method == "GET";   // wie bei den Bildern: Einstellungen gehen auch per GET (Handy-Browser, Tests)
  if (path == "/api/live" && method == "GET") {
    r.body = status_json(feed);
  } else if (path == "/api/live/search" && method == "GET") {
    std::string q;
    qget(query, "q", q);
    std::vector<Place> pl;
    std::string e;
    if (!feed.search(q, pl, e)) { err(r, 400, e); return true; }
    std::string s = "{\"results\":[";
    for (size_t i = 0; i < pl.size(); i++) {
      const Place &p = pl[i];
      if (i) s += ",";
      char b[64];
      std::snprintf(b, sizeof b, ",\"lat\":%.5f,\"lon\":%.5f}", p.lat, p.lon);
      s += "{\"name\":\"" + json_escape(p.name.c_str()) + "\",\"label\":\"" + json_escape((p.label() + (p.postcode.empty() ? "" : " (" + p.postcode + ")")).c_str()) +
           "\",\"region\":\"" + json_escape(p.region.c_str()) + "\",\"country\":\"" + json_escape(p.country.c_str()) + "\",\"postcode\":\"" + json_escape(p.postcode.c_str()) + "\"" + b;
    }
    s += "]}";
    r.body = s;
  } else if (path == "/api/live/set" && post) {
    WeatherCfg w = live_cfg().weather();
    ClockCfg c = live_cfg().clock();
    std::string v;
    int n;
    double a, o;
    bool place_changed = false;
    std::string clr;
    if (qget(query, "clear", clr) && clr == "1") { w.has_place = false; w.place.clear(); place_changed = true; }
    else if (qget(query, "place", v) && qdouble(query, "lat", a) && qdouble(query, "lon", o)) {
      if (v.empty()) { err(r, 400, "Ortsname fehlt"); return true; }
      if (a < -90 || a > 90 || o < -180 || o > 180) { err(r, 400, "Koordinaten ausserhalb des gueltigen Bereichs"); return true; }
      w.has_place = true; w.place = v; w.lat = a; w.lon = o;
      place_changed = true;
    }
    if (qint(query, "minmax", n)) w.minmax = n != 0;
    if (qint(query, "rain", n)) w.rain = n != 0;
    if (qint(query, "wind", n)) w.wind = n != 0;
    if (qint(query, "tomorrow", n)) w.tomorrow = n != 0;
    if (qint(query, "wpage", n)) w.page_s = n;
    if (qint(query, "refresh", n)) w.refresh_min = n;
    if (qint(query, "pages", n)) c.pages = n;
    if (qint(query, "cpage", n)) c.page_s = n;
    if (qint(query, "fx", n)) {
      if (!(n == 0 || n == 3 || n == 4 || n == 5 || n == 6 || n == 10)) { err(r, 400, "Unbekannter Uebergangseffekt"); return true; }
      c.fx = n;
    }
    live_cfg().set_weather(w);
    live_cfg().set_clock(c);
    if (place_changed) feed.refresh_now();
    r.body = status_json(feed);
  } else if (path == "/api/live/refresh" && post) {
    feed.refresh_now();
    r.body = status_json(feed);
  } else {
    err(r, 404, "Unbekannte Anfrage");
  }
  return true;
}

}  // namespace cube
