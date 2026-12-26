#include "bild.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gifdec.h"
#include "webctl.h"

namespace cube {
namespace bild {

namespace {

constexpr size_t kHeader = 52;  // magic 4, w 2, h 2, n 2, mode 1, fit 1, name 32, fx 1, Farbe 3, Bewegung 1, frei 3 (CIM3; CIM2: 48 Bytes ohne Bewegung, CIM1: 44 Bytes ohne fx/Farbe)
constexpr size_t kHeader2 = 48;
constexpr size_t kHeader1 = 44;
constexpr int kMaxSide = 512;   // laengste Seite eines gespeicherten Standbildes
constexpr int kGifSide = 128;   // laengste Seite eines GIFs nach dem Verkleinern
constexpr int kGifFrames = 100;

inline void put16(uint8_t *p, int v) { p[0] = (uint8_t)(v & 255); p[1] = (uint8_t)((v >> 8) & 255); }
inline int get16(const uint8_t *p) { return p[0] | (p[1] << 8); }

bool read_all(const std::string &path, std::vector<uint8_t> &out) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  const long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n < (long)kHeader) { fclose(f); return false; }
  out.resize((size_t)n);
  const bool ok = fread(out.data(), 1, out.size(), f) == out.size();
  fclose(f);
  return ok;
}

// Alte Dateien (CIM1 mit 44, CIM2 mit 48 Bytes Kopf) in das neue Format (CIM3) umschreiben
void migrate_file(const std::string &path) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) return;
  uint8_t magic[4] = {};
  const bool got = fread(magic, 1, 4, f) == 4;
  const bool is1 = got && memcmp(magic, "CIM1", 4) == 0, is2 = got && memcmp(magic, "CIM2", 4) == 0;
  if (!is1 && !is2) { fclose(f); return; }
  fseek(f, 0, SEEK_END);
  const long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n < (long)kHeader1) { fclose(f); return; }
  std::vector<uint8_t> raw((size_t)n);
  const bool ok = fread(raw.data(), 1, raw.size(), f) == raw.size();
  fclose(f);
  if (!ok) return;
  if (is1) {   // CIM1 -> CIM2: Farbeffekt 0 und Farbe weiss einfuegen
    std::vector<uint8_t> out;
    out.reserve(raw.size() + 8);
    out.insert(out.end(), raw.begin(), raw.begin() + (long)kHeader1);
    out.push_back(0); out.push_back(255); out.push_back(255); out.push_back(255);
    out.insert(out.end(), raw.begin() + (long)kHeader1, raw.end());
    raw.swap(out);
  }
  if (raw.size() < kHeader2) return;
  // CIM2 -> CIM3: vier Bytes (Bewegung 0, drei frei) hinter den Kopf
  raw.insert(raw.begin() + (long)kHeader2, 4, 0);
  memcpy(raw.data(), "CIM3", 4);
  const std::string tmp = path + ".mig";
  FILE *w = fopen(tmp.c_str(), "wb");
  if (!w) return;
  const bool wok = fwrite(raw.data(), 1, raw.size(), w) == raw.size();
  fclose(w);
  if (!wok || rename(tmp.c_str(), path.c_str()) != 0) unlink(tmp.c_str());
}

bool parse_header(const uint8_t *h, size_t n, Meta &m) {
  if (n < kHeader || memcmp(h, "CIM3", 4) != 0) return false;
  m.w = get16(h + 4);
  m.h = get16(h + 6);
  m.n = get16(h + 8);
  m.mode = h[10] < kModes ? h[10] : 0;
  m.fit = h[11] ? 1 : 0;
  m.fx = h[44] < kFxCount ? h[44] : 0;
  m.col[0] = h[45]; m.col[1] = h[46]; m.col[2] = h[47];
  m.motion = h[48] < kMvCount ? h[48] : 0;
  char nm[33];
  memcpy(nm, h + 12, 32);
  nm[32] = 0;
  m.name = nm;
  return m.w > 0 && m.h > 0 && m.n > 0;
}

}  // namespace

std::string clean_name(const std::string &s) {
  std::string o;
  for (unsigned char c : s) {
    if (c < 32 || c == 127) continue;
    o += (char)c;
  }
  while (!o.empty() && o.front() == ' ') o.erase(o.begin());
  while (!o.empty() && o.back() == ' ') o.pop_back();
  if (o.size() > 31) {  // an einer UTF-8-Grenze kuerzen
    size_t k = 31;
    while (k > 0 && ((unsigned char)o[k] & 0xC0) == 0x80) k--;
    o.resize(k);
  }
  return o;
}

void apply_fx(uint8_t *p, int fx, const uint8_t *col) {
  switch (fx) {
    case kFxInvert: {
      // Negativ mit Schwarzpunkt: fast weisse Hintergruende (z. B. 235) wuerden sonst als schwach flimmernde Punkte (20) stehen bleiben
      constexpr int kBlack = 40;
      for (int i = 0; i < 3; i++) {
        const int v = 255 - p[i];
        p[i] = (uint8_t)(v <= kBlack ? 0 : (v - kBlack) * 255 / (255 - kBlack));
      }
      break;
    }
    case kFxGray: { const uint8_t g = (uint8_t)((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8); p[0] = p[1] = p[2] = g; break; }
    case kFxTint: {
      const int g = (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
      p[0] = (uint8_t)(g * col[0] / 255); p[1] = (uint8_t)(g * col[1] / 255); p[2] = (uint8_t)(g * col[2] / 255);
      break;
    }
    default: break;
  }
}

Store &store() {
  static Store s;
  return s;
}

void Store::give_owner(const std::string &path) const {
  if (owner_uid_ != (unsigned)-1) (void)!chown(path.c_str(), owner_uid_, owner_gid_);
}

bool Store::read_meta(const std::string &id, Meta &m) const {
  const std::string p = path_of(id);
  FILE *f = fopen(p.c_str(), "rb");
  if (!f) return false;
  uint8_t h[kHeader];
  const bool ok = fread(h, 1, kHeader, f) == kHeader;
  struct stat st;
  const bool have = fstat(fileno(f), &st) == 0;
  fclose(f);
  if (!ok || !have || !parse_header(h, kHeader, m)) return false;
  m.id = id;
  m.bytes = (uint32_t)st.st_size;
  return true;
}

bool Store::set_dir(const std::string &dir, const std::string &owner_like) {
  std::lock_guard<std::mutex> g(mu_);
  dir_ = dir;
  struct stat st;
  if (!owner_like.empty() && stat(owner_like.c_str(), &st) == 0) { owner_uid_ = st.st_uid; owner_gid_ = st.st_gid; }
  if (mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) return false;
  give_owner(dir);
  meta_.clear();
  DIR *d = opendir(dir.c_str());
  if (!d) return false;
  while (dirent *e = readdir(d)) {
    const std::string fn = e->d_name;
    if (fn.size() != 9 || fn.compare(4, 5, ".cimg") != 0) continue;
    migrate_file(dir + "/" + fn);
    Meta m;
    if (read_meta(fn.substr(0, 4), m)) meta_.push_back(m);
  }
  closedir(d);
  std::sort(meta_.begin(), meta_.end(), [](const Meta &a, const Meta &b) { return a.id < b.id; });
  cur_id_.clear();
  cur_.reset();
  FILE *f = fopen((dir + "/aktuell.txt").c_str(), "r");
  if (f) {
    char b[16] = {};
    if (fgets(b, sizeof b, f)) {
      std::string id = b;
      while (!id.empty() && (id.back() == '\n' || id.back() == '\r')) id.pop_back();
      for (const Meta &m : meta_) if (m.id == id) { cur_id_ = id; break; }
    }
    fclose(f);
  }
  if (cur_id_.empty() && !meta_.empty()) cur_id_ = meta_.back().id;
  if (!cur_id_.empty()) cur_ = read_image(cur_id_);
  gen_++;
  return true;
}

void Store::save_current() const {
  const std::string p = dir_ + "/aktuell.txt";
  FILE *f = fopen(p.c_str(), "w");
  if (!f) return;
  fprintf(f, "%s\n", cur_id_.c_str());
  fclose(f);
  give_owner(p);
}

std::shared_ptr<Image> Store::read_image(const std::string &id) const {
  std::vector<uint8_t> raw;
  if (!read_all(path_of(id), raw)) return nullptr;
  Meta m;
  if (!parse_header(raw.data(), raw.size(), m)) return nullptr;
  const size_t px = (size_t)m.w * m.h * 3, nd = (size_t)m.n * 2;
  if (raw.size() < kHeader + nd + px * (size_t)m.n) return nullptr;
  auto im = std::make_shared<Image>();
  im->id = id;
  im->name = m.name;
  im->w = m.w; im->h = m.h; im->n = m.n; im->mode = m.mode; im->fit = m.fit; im->fx = m.fx; im->motion = m.motion;
  for (int i = 0; i < 3; i++) im->col[i] = m.col[i];
  for (int i = 0; i < m.n; i++) im->delay_ms.push_back((uint16_t)std::max(20, get16(&raw[kHeader + (size_t)i * 2])));
  im->rgb = std::make_shared<const std::vector<uint8_t>>(raw.begin() + (long)(kHeader + nd), raw.begin() + (long)(kHeader + nd + px * (size_t)m.n));
  return im;
}

std::string Store::write_new(const std::string &name, int mode, int fit, int fx, int col, int motion, int w, int h, int n, const std::vector<uint16_t> &delays, const uint8_t *rgb, std::string &err) {
  if ((int)meta_.size() >= kMaxImages) { err = "Speicher voll (hoechstens 40 Bilder)"; return ""; }
  int next = 1;
  for (const Meta &m : meta_) next = std::max(next, atoi(m.id.c_str()) + 1);
  if (next > 9999) { err = "keine Nummer mehr frei"; return ""; }
  char idb[16];
  snprintf(idb, sizeof idb, "%04d", next);
  const std::string id = idb;
  std::vector<uint8_t> hd(kHeader + (size_t)n * 2, 0);
  memcpy(hd.data(), "CIM3", 4);
  put16(&hd[4], w); put16(&hd[6], h); put16(&hd[8], n);
  hd[10] = (uint8_t)(mode < 0 || mode >= kModes ? 0 : mode);
  hd[11] = (uint8_t)(fit ? 1 : 0);
  hd[44] = (uint8_t)(fx < 0 || fx >= kFxCount ? 0 : fx);
  hd[45] = (uint8_t)((col >> 16) & 255); hd[46] = (uint8_t)((col >> 8) & 255); hd[47] = (uint8_t)(col & 255);
  hd[48] = (uint8_t)(motion < 0 || motion >= kMvCount ? 0 : motion);
  const std::string nm = clean_name(name);
  memcpy(&hd[12], nm.data(), std::min<size_t>(nm.size(), 32));
  for (int i = 0; i < n; i++) put16(&hd[kHeader + (size_t)i * 2], i < (int)delays.size() ? delays[(size_t)i] : 100);
  const std::string tmp = dir_ + "/neu.tmp", fin = path_of(id);
  FILE *f = fopen(tmp.c_str(), "wb");
  if (!f) { err = "Datei nicht anlegbar"; return ""; }
  const size_t px = (size_t)w * h * 3 * (size_t)n;
  const bool ok = fwrite(hd.data(), 1, hd.size(), f) == hd.size() && fwrite(rgb, 1, px, f) == px;
  fclose(f);
  if (!ok || rename(tmp.c_str(), fin.c_str()) != 0) { unlink(tmp.c_str()); err = "Schreiben fehlgeschlagen (Speicherkarte voll?)"; return ""; }
  give_owner(fin);
  Meta m;
  if (read_meta(id, m)) meta_.push_back(m);
  return id;
}

std::string Store::add_rgb(const std::string &name, int mode, int fit, int w, int h, const uint8_t *rgb, size_t len, std::string &err, int fx, int col, int motion) {
  if (w < 1 || h < 1 || w > 4096 || h > 4096 || len != (size_t)w * h * 3) { err = "Bilddaten passen nicht zur Groesse"; return ""; }
  std::lock_guard<std::mutex> g(mu_);
  std::string id;
  const int big = std::max(w, h);
  if (big > kMaxSide) {
    const int dw = std::max(1, (int)((long long)w * kMaxSide / big)), dh = std::max(1, (int)((long long)h * kMaxSide / big));
    std::vector<uint8_t> sc((size_t)dw * dh * 3);
    box_scale(rgb, w, h, dw, dh, sc.data());
    id = write_new(name, mode, fit, fx, col, motion, dw, dh, 1, {100}, sc.data(), err);
  } else {
    id = write_new(name, mode, fit, fx, col, motion, w, h, 1, {100}, rgb, err);
  }
  if (id.empty()) return "";
  cur_id_ = id; cur_ = read_image(id); gen_++; save_current();
  return id;
}

std::string Store::add_gif(const std::string &name, int mode, int fit, const uint8_t *d, size_t len, std::string &err, int fx, int col, int motion) {
  Decoded dec;
  if (!decode_gif(d, len, kGifSide, kGifFrames, dec, err)) return "";
  std::lock_guard<std::mutex> g(mu_);
  const std::string id = write_new(name, mode, fit, fx, col, motion, dec.w, dec.h, (int)dec.delay_ms.size(), dec.delay_ms, dec.rgb.data(), err);
  if (id.empty()) return "";
  cur_id_ = id; cur_ = read_image(id); gen_++; save_current();
  return id;
}

bool Store::update(const std::string &id, int mode, int fit, const std::string *name, int fx, int col, int motion) {
  std::lock_guard<std::mutex> g(mu_);
  Meta *mm = nullptr;
  for (Meta &m : meta_) if (m.id == id) mm = &m;
  if (!mm) return false;
  const int fd = open(path_of(id).c_str(), O_WRONLY);
  if (fd < 0) return false;
  if (mode >= 0 && mode < kModes) { const uint8_t v = (uint8_t)mode; (void)!pwrite(fd, &v, 1, 10); mm->mode = v; }
  if (fit >= 0) { const uint8_t v = fit ? 1 : 0; (void)!pwrite(fd, &v, 1, 11); mm->fit = v; }
  if (fx >= 0 && fx < kFxCount) { const uint8_t v = (uint8_t)fx; (void)!pwrite(fd, &v, 1, 44); mm->fx = v; }
  if (motion >= 0 && motion < kMvCount) { const uint8_t v = (uint8_t)motion; (void)!pwrite(fd, &v, 1, 48); mm->motion = v; }
  if (col >= 0) {
    const uint8_t c3[3] = {(uint8_t)((col >> 16) & 255), (uint8_t)((col >> 8) & 255), (uint8_t)(col & 255)};
    (void)!pwrite(fd, c3, 3, 45);
    for (int i = 0; i < 3; i++) mm->col[i] = c3[i];
  }
  if (name) {
    char nm[32] = {};
    const std::string c = clean_name(*name);
    memcpy(nm, c.data(), std::min<size_t>(c.size(), 31));
    (void)!pwrite(fd, nm, 32, 12);
    mm->name = c;
  }
  close(fd);
  if (id == cur_id_) { cur_ = read_image(id); gen_++; }
  return true;
}

bool Store::remove(const std::string &id) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = std::find_if(meta_.begin(), meta_.end(), [&](const Meta &m) { return m.id == id; });
  if (it == meta_.end()) return false;
  unlink(path_of(id).c_str());
  meta_.erase(it);
  if (id == cur_id_) {
    cur_id_ = meta_.empty() ? "" : meta_.back().id;
    cur_ = cur_id_.empty() ? nullptr : read_image(cur_id_);
    gen_++;
    save_current();
  }
  return true;
}

bool Store::set_current(const std::string &id) {
  std::lock_guard<std::mutex> g(mu_);
  if (std::none_of(meta_.begin(), meta_.end(), [&](const Meta &m) { return m.id == id; })) return false;
  if (id == cur_id_ && cur_) return true;
  cur_id_ = id;
  cur_ = read_image(id);
  gen_++;
  save_current();
  return cur_ != nullptr;
}

std::shared_ptr<const Image> Store::current() { std::lock_guard<std::mutex> g(mu_); return cur_; }
std::string Store::current_id() { std::lock_guard<std::mutex> g(mu_); return cur_id_; }
uint32_t Store::generation() { std::lock_guard<std::mutex> g(mu_); return gen_; }
int Store::count() { std::lock_guard<std::mutex> g(mu_); return (int)meta_.size(); }

static std::string hex6(const uint8_t *c) { char b[8]; snprintf(b, sizeof b, "%02x%02x%02x", c[0], c[1], c[2]); return b; }

std::string Store::list_json_locked() const {
  std::string s = "{\"cur\":\"" + cur_id_ + "\",\"max\":" + std::to_string(kMaxImages) + ",\"imgs\":[";
  for (size_t i = 0; i < meta_.size(); i++) {
    const Meta &m = meta_[i];
    if (i) s += ",";
    s += "{\"id\":\"" + m.id + "\",\"name\":\"" + json_escape(m.name.c_str()) + "\",\"w\":" + std::to_string(m.w) + ",\"h\":" + std::to_string(m.h) +
         ",\"n\":" + std::to_string(m.n) + ",\"mode\":" + std::to_string(m.mode) + ",\"fit\":" + std::to_string(m.fit) + ",\"fx\":" + std::to_string(m.fx) + ",\"col\":\"" + hex6(m.col) + "\",\"mv\":" + std::to_string(m.motion) + ",\"bytes\":" + std::to_string(m.bytes) + "}";
  }
  return s + "]}";
}
std::string Store::list_json() { std::lock_guard<std::mutex> g(mu_); return list_json_locked(); }

bool Store::thumb_bmp(const std::string &id, std::string &out) {
  std::shared_ptr<Image> im;
  {
    std::lock_guard<std::mutex> g(mu_);
    if (std::none_of(meta_.begin(), meta_.end(), [&](const Meta &m) { return m.id == id; })) return false;
    im = read_image(id);
  }
  if (!im || !im->rgb) return false;
  const int fxm = im->fx;
  const uint8_t *colm = im->col;
  const int big = std::max(im->w, im->h);
  const int tw = big > 96 ? std::max(1, im->w * 96 / big) : im->w, th = big > 96 ? std::max(1, im->h * 96 / big) : im->h;
  std::vector<uint8_t> t((size_t)tw * th * 3);
  box_scale(im->rgb->data(), im->w, im->h, tw, th, t.data());
  const int rowb = (tw * 3 + 3) & ~3;
  const uint32_t sz = 54 + (uint32_t)rowb * th;
  std::string b(sz, '\0');
  auto w32 = [&](size_t o, uint32_t v) { for (int i = 0; i < 4; i++) b[o + (size_t)i] = (char)((v >> (8 * i)) & 255); };
  b[0] = 'B'; b[1] = 'M';
  w32(2, sz); w32(10, 54); w32(14, 40); w32(18, (uint32_t)tw); w32(22, (uint32_t)th);
  b[26] = 1; b[28] = 24; w32(34, (uint32_t)rowb * th);
  for (int y = 0; y < th; y++) {
    char *row = &b[54 + (size_t)(th - 1 - y) * rowb];
    for (int x = 0; x < tw; x++) {
      const uint8_t *p = &t[((size_t)y * tw + x) * 3];
      uint8_t q[3] = {p[0], p[1], p[2]};
      if (fxm) apply_fx(q, fxm, colm);
      row[x * 3] = (char)q[2]; row[x * 3 + 1] = (char)q[1]; row[x * 3 + 2] = (char)q[0];
    }
  }
  out = std::move(b);
  return true;
}

// ---------------------------------------------------------------------------------------------- Animation

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kFlatHalf = 22.0f;   // halbe Seite des Quadrats in der Raute einer Flaeche (Pixel)
constexpr float kVtxCover = 1.633f;  // Umkreisradius des Sechsecks (Wuerfel von der Ecke gesehen), Kantenlaenge 2
constexpr float kVtxFit = 1.15f;
// Bezugsachsen: U0 = Raumdiagonale (oben), E1/E2 = waagerecht
const float U0[3] = {0.57735027f, 0.57735027f, 0.57735027f};
const float E1[3] = {0.70710678f, -0.70710678f, 0.0f};
const float E2[3] = {0.40824829f, 0.40824829f, -0.81649658f};

inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// Quadratkoordinaten (0..1) -> Bildkoordinaten unter Beruecksichtigung des Seitenverhaeltnisses; false = ausserhalb
bool fit_uv(float nx, float ny, float a, int fit, float &u, float &v) {
  if (nx < 0 || nx > 1 || ny < 0 || ny > 1) return false;
  const bool wide = a > 1.0f;
  if (fit == 0) {  // Fuellen: die kuerzere Seite fuellt das Quadrat, der Rest wird abgeschnitten
    if (wide) { u = 0.5f + (nx - 0.5f) / a; v = ny; } else { u = nx; v = 0.5f + (ny - 0.5f) * a; }
  } else {         // Einpassen: die laengere Seite fuellt das Quadrat, der Rest bleibt schwarz
    if (wide) { u = nx; v = 0.5f + (ny - 0.5f) * a; } else { u = 0.5f + (nx - 0.5f) / a; v = ny; }
  }
  return u >= 0 && u <= 1 && v >= 0 && v <= 1;
}

void bilin(const uint8_t *src, int w, int h, float u, float v, bool wrap, uint8_t *o) {
  const float x = u * w - 0.5f, y = v * h - 0.5f;
  int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
  const float fx = x - x0, fy = y - y0;
  int x1 = x0 + 1, y1 = y0 + 1;
  if (wrap) { x0 = ((x0 % w) + w) % w; x1 = ((x1 % w) + w) % w; }
  else { x0 = std::max(0, std::min(w - 1, x0)); x1 = std::max(0, std::min(w - 1, x1)); }
  y0 = std::max(0, std::min(h - 1, y0)); y1 = std::max(0, std::min(h - 1, y1));
  const uint8_t *p00 = src + ((size_t)y0 * w + x0) * 3, *p10 = src + ((size_t)y0 * w + x1) * 3;
  const uint8_t *p01 = src + ((size_t)y1 * w + x0) * 3, *p11 = src + ((size_t)y1 * w + x1) * 3;
  for (int c = 0; c < 3; c++) {
    const float top = p00[c] + (p10[c] - p00[c]) * fx, bot = p01[c] + (p11[c] - p01[c]) * fx;
    o[c] = (uint8_t)(top + (bot - top) * fy + 0.5f);
  }
}

// Drehung, die a auf b dreht (Einheitsvektoren), als 3x3-Matrix (Zeilen)
void rot_from_to(const float a[3], const float b[3], float m[9]) {
  float k[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  const float c = dot3(a, b);
  float s = std::sqrt(dot3(k, k));
  if (s < 1e-5f) {
    if (c > 0) { m[0] = 1; m[1] = 0; m[2] = 0; m[3] = 0; m[4] = 1; m[5] = 0; m[6] = 0; m[7] = 0; m[8] = 1; return; }
    k[0] = E1[0]; k[1] = E1[1]; k[2] = E1[2]; s = 0;  // genau auf dem Kopf: halbe Drehung um eine waagerechte Achse
  } else {
    k[0] /= s; k[1] /= s; k[2] /= s;
  }
  const float sn = s, cs = c, t = 1 - cs;
  const float x = k[0], y = k[1], z = k[2];
  m[0] = cs + x * x * t;     m[1] = x * y * t - z * sn; m[2] = x * z * t + y * sn;
  m[3] = y * x * t + z * sn; m[4] = cs + y * y * t;     m[5] = y * z * t - x * sn;
  m[6] = z * x * t - y * sn; m[7] = z * y * t + x * sn; m[8] = cs + z * z * t;
}

}  // namespace

BildAnim::BildAnim(const CubeLayout &layout) {
  make_panel_maps(layout, pm_);
  pos_.resize((size_t)6 * 4096 * 3);
  for (int f = 0; f < 6; f++)
    for (int v = 0; v < FACE; v++)
      for (int u = 0; u < FACE; u++) {
        float *p = &pos_[((size_t)f * 4096 + (size_t)v * 64 + (size_t)u) * 3];
        for (int i = 0; i < 3; i++) p[i] = geo_.g[f].p0[i] + geo_.g[f].ru[i] * u + geo_.g[f].rv[i] * v;
      }
  tu_.assign((size_t)6 * 4096, -1.0f);
  tv_.assign((size_t)6 * 4096, -1.0f);
}

void BildAnim::reload() {
  img_ = store().current();
  gen_ = store().generation();
  t_ms_ = 0;
  motion_.set(img_ ? img_->motion : 0, gen_ * 2654435761u + 12345u);
  if (img_ && img_->mode != kHorizon) build_static();
}

bool BildAnim::map_pixel(int face, int idx, const float p[3], float &u, float &v) const {
  const int mode = img_->mode, fit = img_->fit;
  const float a = (float)img_->w / (float)img_->h;
  switch (mode) {
    case kFlat: {
      const float X = ff_.ox[face] + ff_.ax[face] * (float)(idx & 63) + ff_.bx[face] * (float)(idx >> 6);
      const float Y = ff_.oy[face] + ff_.ay[face] * (float)(idx & 63) + ff_.by[face] * (float)(idx >> 6);
      return fit_uv(X / (2 * kFlatHalf) + 0.5f, Y / (2 * kFlatHalf) + 0.5f, a, fit, u, v);
    }
    case kVertex: {
      const float S = fit ? kVtxFit : kVtxCover;
      const float x = dot3(p, E1) * (face < 3 ? 1.0f : -1.0f), y = dot3(p, E2);  // untere Flaechen von unten gesehen: spiegeln
      return fit_uv(x / (2 * S) + 0.5f, 0.5f - y / (2 * S), a, fit, u, v);
    }
    default: {  // Standard, Horizon: Rundumbild
      const float n = std::sqrt(dot3(p, p));
      if (n < 1e-6f) return false;
      const float lon = std::atan2(dot3(p, E2), dot3(p, E1));
      const float lat = std::asin(clampf(dot3(p, U0) / n, -1.0f, 1.0f));
      float uu = lon / (2 * kPi) + 0.5f;
      if (fit) uu = uu * (2.0f / a);  // Seitenverhaeltnis erhalten: Hoehe = 180 Grad, Breite entsprechend, rundherum wiederholt
      uu -= std::floor(uu);
      u = uu;
      v = 0.5f - lat / kPi;
      return true;
    }
  }
}

void BildAnim::build_static() {
  for (int f = 0; f < 6; f++)
    for (int i = 0; i < 4096; i++) {
      const size_t k = (size_t)f * 4096 + (size_t)i;
      float u, v;
      if (map_pixel(f, i, &pos_[k * 3], u, v)) { tu_[k] = u; tv_[k] = v; } else { tu_[k] = -1; tv_[k] = -1; }
    }
}

bool BildAnim::uv_of(int face, int u, int v, float &ou, float &ov) const {
  if (!img_) return false;
  const int idx = v * 64 + u;
  float p[3];
  const float *q = &pos_[((size_t)face * 4096 + (size_t)idx) * 3];
  if (img_->mode == kHorizon) {
    for (int r = 0; r < 3; r++) p[r] = rot_[r * 3] * q[0] + rot_[r * 3 + 1] * q[1] + rot_[r * 3 + 2] * q[2];
  } else {
    p[0] = q[0]; p[1] = q[1]; p[2] = q[2];
  }
  return map_pixel(face, idx, p, ou, ov);
}

int BildAnim::frame_index() const {
  if (!img_ || img_->n <= 1) return 0;
  uint32_t total = 0;
  for (uint16_t d : img_->delay_ms) total += d;
  if (total == 0) return 0;
  float t = std::fmod(t_ms_, (float)total);
  for (int i = 0; i < img_->n; i++) {
    if (t < img_->delay_ms[(size_t)i]) return i;
    t -= img_->delay_ms[(size_t)i];
  }
  return img_->n - 1;
}

void BildAnim::update(uint32_t dt_ms) {
  if (store().generation() != gen_) reload();
  t_ms_ += (float)dt_ms;
  pulse_ += dt_ms * 0.001f;
  motion_.step(dt_ms * 0.001f);
  if (img_ && img_->mode == kHorizon) {
    // "Oben" aus der Schwerkraft, geglaettet; beim Schuetteln bleibt der letzte Wert stehen
    float up[3] = {-in_.down[0], -in_.down[1], -in_.down[2]};
    const float len = std::sqrt(dot3(up, up));
    if (len > 0.3f && in_.shake < 0.6f) {
      for (int i = 0; i < 3; i++) up[i] /= len;
      const float al = 1.0f - std::exp(-(float)dt_ms / 150.0f);
      for (int i = 0; i < 3; i++) up_s_[i] += (up[i] - up_s_[i]) * al;
      const float l2 = std::sqrt(dot3(up_s_, up_s_));
      if (l2 > 1e-4f) for (int i = 0; i < 3; i++) up_s_[i] /= l2;
    }
    rot_from_to(up_s_, U0, rot_);
  }
}

void BildAnim::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!img_ || !img_->rgb || img_->w < 1) {  // noch kein Bild: leises Atmen
    const float k = 0.55f + 0.45f * std::sin(pulse_ * 2.0f);
    for (int fc = 0; fc < 6; fc++) {
      const PanelMap &m = pm_[fc];
      SKIN_FACE_LOOP(m, {
        p[0] = (uint8_t)(22 * k); p[1] = (uint8_t)(8 * k); p[2] = (uint8_t)(36 * k);
      });
    }
    return;
  }
  const int w = img_->w, h = img_->h;
  const uint8_t *src = img_->rgb->data() + (size_t)frame_index() * w * h * 3;
  const int fx = img_->fx;
  const uint8_t *col = img_->col;
  const bool horizon = img_->mode == kHorizon;
  const bool wrap = img_->mode == kStandard || horizon;
  const bool mo = motion_.selected() != 0;   // Bewegungseffekt: erst in den Zellspeicher zeichnen, dann verwandeln
  if (mo && cells_.empty()) { cells_.assign((size_t)BildMotion::kCells * 3, 0); cells2_.assign((size_t)BildMotion::kCells * 3, 0); }
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const size_t k = (size_t)fc * 4096 + (size_t)v * 64 + (size_t)u;
      float su, sv;
      bool ok;
      if (horizon) {
        const float *q = &pos_[k * 3];
        const float pr[3] = {rot_[0] * q[0] + rot_[1] * q[1] + rot_[2] * q[2], rot_[3] * q[0] + rot_[4] * q[1] + rot_[5] * q[2], rot_[6] * q[0] + rot_[7] * q[1] + rot_[8] * q[2]};
        ok = map_pixel(fc, v * 64 + u, pr, su, sv);
      } else {
        su = tu_[k]; sv = tv_[k];
        ok = su >= 0;
      }
      uint8_t *o = mo ? &cells_[k * 3] : p;
      if (ok) { bilin(src, w, h, su, sv, wrap, o); if (fx) apply_fx(o, fx, col); } else { o[0] = o[1] = o[2] = 0; }
    });
  }
  if (mo) {
    motion_.apply(cells_.data(), cells2_.data());
    for (int fc = 0; fc < 6; fc++) {
      const PanelMap &m = pm_[fc];
      SKIN_FACE_LOOP(m, {
        const uint8_t *c2 = &cells2_[((size_t)fc * 4096 + (size_t)v * 64 + (size_t)u) * 3];
        p[0] = c2[0]; p[1] = c2[1]; p[2] = c2[2];
      });
    }
  }
}

}  // namespace bild
}  // namespace cube
