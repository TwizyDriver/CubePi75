#include "alarmweb.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "webctl.h"

namespace cube {

namespace {

std::string qraw(const std::string &q, const char *key, bool &found) {
  const std::string k = std::string(key) + "=";
  size_t p = 0;
  found = false;
  while (p <= q.size()) {
    size_t e = q.find('&', p);
    if (e == std::string::npos) e = q.size();
    if (q.compare(p, k.size(), k) == 0) { found = true; return q.substr(p + k.size(), e - p - k.size()); }
    p = e + 1;
  }
  return "";
}

std::string url_dec(const std::string &s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o += ' ';
    else if (s[i] == '%' && i + 2 < s.size() + 0 && std::isxdigit((unsigned char)s[i + 1]) && std::isxdigit((unsigned char)s[i + 2])) {
      o += (char)std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else o += s[i];
  }
  return o;
}

bool qnum(const std::string &q, const char *key, double &out) {
  bool f;
  const std::string v = qraw(q, key, f);
  if (!f || v.empty()) return false;
  char *end = nullptr;
  const double n = std::strtod(v.c_str(), &end);
  if (!end || *end != 0 || !std::isfinite(n)) return false;
  out = n;
  return true;
}

bool qint(const std::string &q, const char *key, int &out) {
  double d;
  if (!qnum(q, key, d) || d != std::floor(d) || std::fabs(d) > 1e9) return false;
  out = (int)d;
  return true;
}

void err(LiveReply &r, int status, const char *msg) {
  r.status = status;
  r.body = std::string("{\"error\":\"") + json_escape(msg) + "\"}";
}

std::string status_json(AlarmHub &hub) {
  const TimerSnap t = hub.timer();
  const RingSnap g = hub.ring();
  const SandCfg sd = hub.sand();
  char b[200];
  std::string s;
  std::snprintf(b, sizeof b, "{\"timer\":{\"active\":%s,\"running\":%s,\"total\":%.0f,\"left\":%.1f,\"view\":%d}", t.active ? "true" : "false", t.running ? "true" : "false", t.total_s, t.left_s, t.view);
  s += b;
  std::snprintf(b, sizeof b, ",\"ring\":{\"on\":%s,\"kind\":%d,\"idx\":%d,\"h\":%d,\"m\":%d,\"since\":%.0f}", g.on ? "true" : "false", g.kind, g.idx, g.h, g.m, g.since_s);
  s += b;
  std::snprintf(b, sizeof b, ",\"snooze\":%.0f,\"alarms\":[", hub.snooze_left_s());
  s += b;
  for (int i = 0; i < AlarmHub::kMax; i++) {
    const AlarmEntry a = hub.alarm(i);
    std::snprintf(b, sizeof b, "%s{\"i\":%d,\"on\":%d,\"h\":%d,\"m\":%d,\"days\":%d}", i ? "," : "", i, a.on ? 1 : 0, a.h, a.m, a.days);
    s += b;
  }
  s += "],\"plans\":[";
  for (int i = 0; i < AlarmHub::kMaxPlan; i++) {
    const PlanEntry p = hub.plan(i);
    std::snprintf(b, sizeof b, "%s{\"i\":%d,\"on\":%d,\"h\":%d,\"m\":%d,\"days\":%d,\"off\":%d,\"bright\":%d,\"anim\":\"", i ? "," : "", i, p.on ? 1 : 0, p.h, p.m, p.days, p.off ? 1 : 0, p.bright);
    s += b;
    s += json_escape(p.anim.c_str()) + "\"}";
  }
  std::snprintf(b, sizeof b, "],\"blank\":%s,\"sand\":{\"mode\":%d,\"dur\":%d}}", hub.blank() ? "true" : "false", sd.mode, sd.default_s);
  s += b;
  return s;
}

}  // namespace

bool alarm_handle_api(AlarmHub &hub, const std::string &method, const std::string &path, const std::string &query, LiveReply &r) {
  const bool is_alarm = path == "/api/alarm" || path.rfind("/api/alarm/", 0) == 0;
  const bool is_timer = path.rfind("/api/timer/", 0) == 0;
  const bool is_sand = path.rfind("/api/sand/", 0) == 0;
  const bool is_plan = path.rfind("/api/plan/", 0) == 0;
  if (!is_alarm && !is_timer && !is_sand && !is_plan) return false;
  r.status = 200;
  const bool act = method == "POST" || method == "GET";
  if (path == "/api/alarm" && method == "GET") { r.body = status_json(hub); return true; }
  if (!act) { err(r, 404, "unbekannte Funktion"); return true; }
  if (path == "/api/timer/start") {
    double s;
    if (!qnum(query, "s", s)) { err(r, 400, "Dauer fehlt (s=Sekunden)"); return true; }
    bool f;
    const std::string v = qraw(query, "view", f);
    const int view = (f && (v == "zahl" || v == "1")) ? 1 : 0;
    if (f && !(v == "zahl" || v == "1" || v == "sanduhr" || v == "0")) { err(r, 400, "view: sanduhr oder zahl"); return true; }
    if (!hub.timer_start(s, view)) { err(r, 400, "Dauer muss zwischen 1 s und 99:59:59 liegen"); return true; }
  } else if (path == "/api/timer/pause") hub.timer_pause();
  else if (path == "/api/timer/resume") hub.timer_resume();
  else if (path == "/api/timer/stop") hub.timer_stop();
  else if (path == "/api/timer/add") {
    double s;
    if (!qnum(query, "s", s) || std::fabs(s) > 3600.0) { err(r, 400, "s muss zwischen -3600 und 3600 liegen"); return true; }
    hub.timer_add(s);
  } else if (path == "/api/alarm/set") {
    int i, h, m, days = 0, on = 1;
    if (!qint(query, "i", i) || i < 0 || i >= AlarmHub::kMax) { err(r, 400, "i muss 0..7 sein"); return true; }
    const AlarmEntry old = hub.alarm(i);
    h = old.h; m = old.m; days = old.days; on = old.on ? 1 : 0;
    int t;
    if (qint(query, "h", t)) { if (t < 0 || t > 23) { err(r, 400, "h muss 0..23 sein"); return true; } h = t; }
    if (qint(query, "m", t)) { if (t < 0 || t > 59) { err(r, 400, "m muss 0..59 sein"); return true; } m = t; }
    if (qint(query, "days", t)) { if (t < 0 || t > 127) { err(r, 400, "days muss 0..127 sein"); return true; } days = t; }
    if (qint(query, "on", t)) on = t != 0;
    AlarmEntry a;
    a.on = on != 0; a.h = h; a.m = m; a.days = days;
    hub.set_alarm(i, a);
  } else if (path == "/api/alarm/clear") {
    int i;
    if (!qint(query, "i", i) || i < 0 || i >= AlarmHub::kMax) { err(r, 400, "i muss 0..7 sein"); return true; }
    hub.clear_alarm(i);
  } else if (path == "/api/alarm/dismiss") hub.dismiss();
  else if (path == "/api/alarm/snooze") {
    int mn = 5;
    qint(query, "min", mn);
    hub.snooze(mn);
  } else if (path == "/api/plan/set") {
    int i, t;
    if (!qint(query, "i", i) || i < 0 || i >= AlarmHub::kMaxPlan) { err(r, 400, "i muss 0..7 sein"); return true; }
    PlanEntry p = hub.plan(i);
    if (qint(query, "h", t)) { if (t < 0 || t > 23) { err(r, 400, "h muss 0..23 sein"); return true; } p.h = t; }
    if (qint(query, "m", t)) { if (t < 0 || t > 59) { err(r, 400, "m muss 0..59 sein"); return true; } p.m = t; }
    if (qint(query, "days", t)) { if (t < 0 || t > 127) { err(r, 400, "days muss 0..127 sein"); return true; } p.days = t; }
    if (qint(query, "on", t)) p.on = t != 0;
    bool f;
    const std::string md = qraw(query, "mode", f);
    if (f) {
      if (md != "off" && md != "on") { err(r, 400, "mode: off oder on"); return true; }
      p.off = md == "off";
    }
    if (qint(query, "bright", t)) { if (t < 0 || t > 100) { err(r, 400, "bright muss 0..100 sein"); return true; } p.bright = t; }
    const std::string an = qraw(query, "anim", f);
    if (f) p.anim = url_dec(an);
    hub.set_plan(i, p);
  } else if (path == "/api/plan/clear") {
    int i;
    if (!qint(query, "i", i) || i < 0 || i >= AlarmHub::kMaxPlan) { err(r, 400, "i muss 0..7 sein"); return true; }
    hub.clear_plan(i);
  } else if (path == "/api/sand/set") {
    SandCfg s = hub.sand();
    int t;
    if (qint(query, "mode", t)) { if (t < 0 || t > 2) { err(r, 400, "mode muss 0..2 sein"); return true; } s.mode = t; }
    if (qint(query, "dur", t)) { if (t < 5 || t > 5940) { err(r, 400, "dur muss 5..5940 sein"); return true; } s.default_s = t; }
    hub.set_sand(s);
  } else { err(r, 404, "unbekannte Funktion"); return true; }
  r.body = status_json(hub);
  return true;
}

}  // namespace cube
