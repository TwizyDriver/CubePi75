// Kleiner JSON-Leser (nur Lesen) fuer die Antworten von Open-Meteo. Reines C++17, ohne Fremdbibliothek.
// Unterstuetzt Objekte, Listen, Zahlen, Texte (mit \uXXXX), true/false/null. Fehler -> parse() gibt false zurueck.
#pragma once
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace cube {
namespace mj {

struct Value {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  double num = 0;
  bool b = false;
  std::string str;
  std::vector<Value> arr;
  std::vector<std::pair<std::string, Value>> obj;

  const Value *get(const char *key) const {
    if (type != Obj) return nullptr;
    for (const auto &kv : obj) if (kv.first == key) return &kv.second;
    return nullptr;
  }
  // Pfad "current.temperature_2m" (nur Objekte)
  const Value *path(const char *p) const {
    const Value *v = this;
    std::string k;
    for (const char *c = p;; c++) {
      if (*c == '.' || *c == 0) {
        v = v ? v->get(k.c_str()) : nullptr;
        k.clear();
        if (*c == 0) break;
      } else k += *c;
    }
    return v;
  }
  double number(double def = 0) const { return type == Num ? num : def; }
  std::string text(const std::string &def = "") const { return type == Str ? str : def; }
  size_t size() const { return type == Arr ? arr.size() : (type == Obj ? obj.size() : 0); }
};

class Parser {
 public:
  Parser(const std::string &s) : s_(s) {}
  bool parse(Value &out) {
    p_ = 0;
    depth_ = 0;
    skip();
    if (!value(out)) return false;
    skip();
    return p_ == s_.size();
  }

 private:
  const std::string &s_;
  size_t p_ = 0;
  int depth_ = 0;

  void skip() { while (p_ < s_.size() && (s_[p_] == ' ' || s_[p_] == '\t' || s_[p_] == '\n' || s_[p_] == '\r')) p_++; }
  bool lit(const char *w) {
    const size_t n = std::strlen(w);
    if (s_.compare(p_, n, w) != 0) return false;
    p_ += n;
    return true;
  }
  static void utf8(std::string &o, unsigned c) {
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
    else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 63)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
  }
  bool hex4(unsigned &v) {
    if (p_ + 4 > s_.size()) return false;
    v = 0;
    for (int i = 0; i < 4; i++) {
      const char c = s_[p_ + i];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
      else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
      else return false;
    }
    p_ += 4;
    return true;
  }
  bool string(std::string &o) {
    if (p_ >= s_.size() || s_[p_] != '"') return false;
    p_++;
    o.clear();
    while (p_ < s_.size()) {
      const char c = s_[p_++];
      if (c == '"') return true;
      if (c != '\\') { o += c; continue; }
      if (p_ >= s_.size()) return false;
      const char e = s_[p_++];
      switch (e) {
        case '"': o += '"'; break;
        case '\\': o += '\\'; break;
        case '/': o += '/'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'n': o += '\n'; break;
        case 'r': o += '\r'; break;
        case 't': o += '\t'; break;
        case 'u': {
          unsigned u;
          if (!hex4(u)) return false;
          if (u >= 0xD800 && u < 0xDC00 && p_ + 1 < s_.size() && s_[p_] == '\\' && s_[p_ + 1] == 'u') {
            p_ += 2;
            unsigned lo;
            if (!hex4(lo)) return false;
            u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
          }
          utf8(o, u);
          break;
        }
        default: return false;
      }
    }
    return false;
  }
  bool value(Value &v) {
    if (++depth_ > 32) return false;
    struct Dec { int &d; ~Dec() { d--; } } dec{depth_};
    skip();
    if (p_ >= s_.size()) return false;
    const char c = s_[p_];
    if (c == '{') {
      p_++;
      v.type = Value::Obj;
      skip();
      if (p_ < s_.size() && s_[p_] == '}') { p_++; return true; }
      for (;;) {
        skip();
        std::string k;
        if (!string(k)) return false;
        skip();
        if (p_ >= s_.size() || s_[p_++] != ':') return false;
        v.obj.emplace_back(k, Value());
        if (!value(v.obj.back().second)) return false;
        skip();
        if (p_ >= s_.size()) return false;
        const char d = s_[p_++];
        if (d == '}') return true;
        if (d != ',') return false;
      }
    }
    if (c == '[') {
      p_++;
      v.type = Value::Arr;
      skip();
      if (p_ < s_.size() && s_[p_] == ']') { p_++; return true; }
      for (;;) {
        v.arr.emplace_back();
        if (!value(v.arr.back())) return false;
        skip();
        if (p_ >= s_.size()) return false;
        const char d = s_[p_++];
        if (d == ']') return true;
        if (d != ',') return false;
      }
    }
    if (c == '"') { v.type = Value::Str; return string(v.str); }
    if (lit("true")) { v.type = Value::Bool; v.b = true; return true; }
    if (lit("false")) { v.type = Value::Bool; v.b = false; return true; }
    if (lit("null")) { v.type = Value::Null; return true; }
    if (c != '-' && (c < '0' || c > '9')) return false;   // kein nan/inf/0x aus strtod
    char *end = nullptr;
    const double n = std::strtod(s_.c_str() + p_, &end);
    if (end == s_.c_str() + p_) return false;
    v.type = Value::Num;
    v.num = n;
    p_ = (size_t)(end - s_.c_str());
    return true;
  }
};

inline bool parse(const std::string &s, Value &out) {
  out = Value();
  Parser p(s);
  return p.parse(out);
}

}  // namespace mj
}  // namespace cube
