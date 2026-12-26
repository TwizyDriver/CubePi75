#include "bildweb.h"

#include <cstdlib>

#include "bild.h"
#include "webctl.h"

namespace cube {
namespace bild {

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

int qint(const std::string &q, const char *key, int def) {
  std::string v;
  if (!qget(q, key, v) || v.empty()) return def;
  char *end = nullptr;
  const long n = strtol(v.c_str(), &end, 10);
  return (end && *end == 0) ? (int)n : def;
}

// Farbe "rrggbb" (mit oder ohne #) aus der Anfrage; -1 wenn nicht angegeben oder ungueltig
int qcolor(const std::string &q, const char *key) {
  std::string v;
  if (!qget(q, key, v)) return -1;
  if (!v.empty() && v[0] == '#') v.erase(0, 1);
  if (v.size() != 6) return -1;
  for (char c : v) if (!isxdigit((unsigned char)c)) return -1;
  return (int)strtol(v.c_str(), nullptr, 16);
}

void err(ApiReply &r, int status, const std::string &msg) {
  r.status = status;
  r.ctype = "application/json; charset=utf-8";
  r.body = "{\"error\":\"" + json_escape(msg.c_str()) + "\"}";
}

}  // namespace

bool handle_api(const std::string &method, const std::string &path, const std::string &query, const std::string &body, ApiReply &r) {
  if (path.rfind("/api/img/", 0) != 0) return false;
  const std::string op = path.substr(9);
  Store &st = store();
  std::string id;
  qget(query, "id", id);
  if (op == "list" && method == "GET") {
    r.body = st.list_json();
  } else if (op == "up" && method == "POST") {
    std::string name = "Bild", kind = "rgb", tmp;
    if (qget(query, "name", tmp) && !clean_name(tmp).empty()) name = tmp;
    if (qget(query, "kind", tmp)) kind = tmp;
    const int mode = qint(query, "mode", 0), fit = qint(query, "fit", 0), fx = qint(query, "fx", 0), mv = qint(query, "mv", 0);
    const int colq = qcolor(query, "col"), col = colq < 0 ? 0xFFFFFF : colq;
    std::string e, nid;
    if (body.empty()) { err(r, 400, "leerer Inhalt"); return true; }
    if (kind == "gif") {
      nid = st.add_gif(name, mode, fit, (const uint8_t *)body.data(), body.size(), e, fx, col, mv);
    } else if (kind == "rgb") {
      const int w = qint(query, "w", 0), h = qint(query, "h", 0);
      nid = st.add_rgb(name, mode, fit, w, h, (const uint8_t *)body.data(), body.size(), e, fx, col, mv);
    } else {
      err(r, 400, "unbekannte Art");
      return true;
    }
    if (nid.empty()) { err(r, 400, e.empty() ? "Hochladen fehlgeschlagen" : e); return true; }
    r.show = true;
    r.body = st.list_json();
    r.body.insert(r.body.size() - 1, ",\"new\":\"" + nid + "\"");
  } else if (op == "show" && (method == "GET" || method == "POST")) {
    if (!st.set_current(id)) { err(r, 404, "Bild nicht gefunden"); return true; }
    r.show = true;
    r.body = st.list_json();
  } else if (op == "set" && (method == "GET" || method == "POST")) {
    std::string nm;
    const bool has_name = qget(query, "name", nm);
    if (!st.update(id, qint(query, "mode", -1), qint(query, "fit", -1), has_name ? &nm : nullptr, qint(query, "fx", -1), qcolor(query, "col"), qint(query, "mv", -1))) { err(r, 404, "Bild nicht gefunden"); return true; }
    r.body = st.list_json();
  } else if (op == "del" && (method == "GET" || method == "POST")) {
    if (!st.remove(id)) { err(r, 404, "Bild nicht gefunden"); return true; }
    r.body = st.list_json();
  } else if (op == "thumb" && method == "GET") {
    std::string bmp;
    if (!st.thumb_bmp(id, bmp)) { err(r, 404, "Bild nicht gefunden"); return true; }
    r.ctype = "image/bmp";
    r.body = std::move(bmp);
  } else {
    err(r, 404, "unbekannt");
  }
  return true;
}

}  // namespace bild
}  // namespace cube
