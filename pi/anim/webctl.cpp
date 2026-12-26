#include "webctl.h"

#include <cstdio>
#include <cstring>

namespace cube {

void WebCmd::merge(const WebCmd &o) {
  if (o.anim >= 0) {
    anim = o.anim;
    next = prev = 0;  // spaetere Direktwahl gilt, fruehere weiter/zurueck sind damit erledigt
  }
  next += o.next;
  prev += o.prev;
  step += o.step;
  if (next > 50) next = 50;
  if (prev > 50) prev = 50;
  if (step > 50) step = 50;
  if (o.bright >= 0) bright = o.bright;
  if (o.auto_s >= 0) auto_s = o.auto_s;
  if (o.imu >= 0) imu = o.imu;
  if (o.audio >= 0) audio = o.audio;
  if (o.power >= 0) power = o.power;
}

bool query_int(const char *query, const char *key, int lo, int hi, int &out) {
  if (!query || !key || !*key) return false;
  const size_t kl = strlen(key);
  const char *p = query;
  while (*p) {
    // p steht am Anfang eines Paares
    if (strncmp(p, key, kl) == 0 && p[kl] == '=') {
      const char *v = p + kl + 1;
      bool neg = false;
      if (*v == '-') { neg = true; v++; }
      if (*v < '0' || *v > '9') return false;
      long val = 0;
      int digits = 0;
      while (*v >= '0' && *v <= '9') {
        if (++digits > 9) return false;
        val = val * 10 + (*v - '0');
        v++;
      }
      if (*v != 0 && *v != '&') return false;  // Muell hinter der Zahl ("12x")
      if (neg) val = -val;
      if (val < lo || val > hi) return false;
      out = (int)val;
      return true;
    }
    const char *amp = strchr(p, '&');
    if (!amp) break;
    p = amp + 1;
  }
  return false;
}

bool parse_cmd(const char *query, int n_anims, WebCmd &out) {
  WebCmd c;
  int v = 0;
  if (n_anims > 0 && query_int(query, "anim", 0, n_anims - 1, v)) c.anim = v;
  if (query_int(query, "next", 1, 50, v)) c.next = v;
  if (query_int(query, "prev", 1, 50, v)) c.prev = v;
  if (query_int(query, "step", 1, 50, v)) c.step = v;
  if (query_int(query, "bright", 0, 255, v)) c.bright = v;
  if (query_int(query, "auto", 0, 86400, v)) c.auto_s = v;
  if (query_int(query, "imu", 0, 1, v)) c.imu = v;
  if (query_int(query, "audio", 0, 1, v)) c.audio = v;
  if (query_int(query, "power", 0, 1, v)) c.power = v;
  if (!c.any()) return false;
  out = c;
  return true;
}

std::string json_escape(const char *s) {
  std::string r;
  if (!s) return r;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    switch (*p) {
      case '"': r += "\\\""; break;
      case '\\': r += "\\\\"; break;
      case '\n': r += "\\n"; break;
      case '\r': r += "\\r"; break;
      case '\t': r += "\\t"; break;
      default:
        if (*p < 0x20) {
          char b[8];
          snprintf(b, sizeof b, "\\u%04x", *p);
          r += b;
        } else {
          r += (char)*p;
        }
    }
  }
  return r;
}

std::string state_json(int anim, int count, int bright, int auto_s, float fps, const char *status, bool ap, const char *ip) {
  char b[96];
  snprintf(b, sizeof b, "{\"anim\":%d,\"count\":%d,\"bright\":%d,\"auto\":%d,\"fps\":%.1f,\"status\":", anim, count, bright, auto_s, (double)fps);
  std::string r = b;
  if (status && *status) r += "\"" + json_escape(status) + "\"";
  else r += "null";
  r += ap ? ",\"ap\":true" : ",\"ap\":false";
  r += ",\"ip\":\"" + json_escape(ip ? ip : "") + "\"}";
  return r;
}

std::string list_json(const char *const *names, int n) {
  std::string r = "[";
  for (int i = 0; i < n; i++) {
    if (i) r += ",";
    r += "\"" + json_escape(names[i]) + "\"";
  }
  return r + "]";
}

}  // namespace cube
