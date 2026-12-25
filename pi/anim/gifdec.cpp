#include "gifdec.h"

#include <algorithm>
#include <cstring>

namespace cube {
namespace bild {

void box_scale(const uint8_t *src, int sw, int sh, int dw, int dh, uint8_t *dst) {
  for (int y = 0; y < dh; y++) {
    const int sy0 = (int)((long long)y * sh / dh);
    const int sy1 = std::max(sy0 + 1, (int)((long long)(y + 1) * sh / dh));
    for (int x = 0; x < dw; x++) {
      const int sx0 = (int)((long long)x * sw / dw);
      const int sx1 = std::max(sx0 + 1, (int)((long long)(x + 1) * sw / dw));
      unsigned acc[3] = {0, 0, 0};
      int cnt = 0;
      for (int yy = sy0; yy < sy1 && yy < sh; yy++)
        for (int xx = sx0; xx < sx1 && xx < sw; xx++) {
          const uint8_t *p = src + ((size_t)yy * sw + xx) * 3;
          acc[0] += p[0]; acc[1] += p[1]; acc[2] += p[2];
          cnt++;
        }
      uint8_t *q = dst + ((size_t)y * dw + x) * 3;
      if (cnt == 0) { q[0] = q[1] = q[2] = 0; continue; }
      q[0] = (uint8_t)((acc[0] + cnt / 2) / cnt);
      q[1] = (uint8_t)((acc[1] + cnt / 2) / cnt);
      q[2] = (uint8_t)((acc[2] + cnt / 2) / cnt);
    }
  }
}

namespace {

struct Reader {
  const uint8_t *d;
  size_t n, pos = 0;
  bool ok(size_t k) const { return pos + k <= n; }
  int u8() { return pos < n ? d[pos++] : -1; }
  int u16() {
    if (!ok(2)) { pos = n; return -1; }
    const int v = d[pos] | (d[pos + 1] << 8);
    pos += 2;
    return v;
  }
};

// Teilbloecke (Laenge, Daten, ..., 0) zusammensetzen
bool read_subblocks(Reader &r, std::vector<uint8_t> &out) {
  for (;;) {
    const int len = r.u8();
    if (len < 0) return false;
    if (len == 0) return true;
    if (!r.ok((size_t)len)) return false;
    out.insert(out.end(), r.d + r.pos, r.d + r.pos + len);
    r.pos += (size_t)len;
  }
}

bool lzw_decode(const std::vector<uint8_t> &data, int min_code, size_t want, std::vector<uint8_t> &out) {
  if (min_code < 2 || min_code > 8) return false;
  const int clear = 1 << min_code, eoi = clear + 1;
  uint16_t prefix[4096];
  uint8_t suffix[4096];
  uint8_t stack[4097];
  int next = eoi + 1, size = min_code + 1, old = -1, first = 0;
  uint32_t bitbuf = 0;
  int bitcnt = 0;
  size_t pos = 0;
  out.clear();
  out.reserve(want);
  for (;;) {
    while (bitcnt < size && pos < data.size()) { bitbuf |= (uint32_t)data[pos++] << bitcnt; bitcnt += 8; }
    if (bitcnt < size) break;  // Daten zu Ende
    int code = (int)(bitbuf & ((1u << size) - 1));
    bitbuf >>= size;
    bitcnt -= size;
    if (code == clear) { size = min_code + 1; next = eoi + 1; old = -1; continue; }
    if (code == eoi) break;
    if (old < 0) {
      if (code >= clear) return false;
      out.push_back((uint8_t)code);
      old = code;
      first = code;
      continue;
    }
    const int in = code;
    int sp = 0;
    if (code >= next) {
      if (code > next) return false;
      stack[sp++] = (uint8_t)first;
      code = old;
    }
    while (code >= clear) {
      if (code >= next || sp >= 4096) return false;
      stack[sp++] = suffix[code];
      code = prefix[code];
    }
    first = code;
    stack[sp++] = (uint8_t)first;
    while (sp > 0) out.push_back(stack[--sp]);
    if (next < 4096) {
      prefix[next] = (uint16_t)old;
      suffix[next] = (uint8_t)first;
      next++;
      if (next == (1 << size) && size < 12) size++;
    }
    old = in;
    if (out.size() >= want) break;
  }
  return true;
}

}  // namespace

bool decode_gif(const uint8_t *d, size_t n, int max_side, int max_frames, Decoded &out, std::string &err) {
  out = Decoded();
  if (n < 13 || (memcmp(d, "GIF87a", 6) != 0 && memcmp(d, "GIF89a", 6) != 0)) { err = "keine GIF-Datei"; return false; }
  Reader r{d, n, 6};
  const int sw = r.u16(), sh = r.u16();
  const int flags = r.u8();
  r.u8();  // Hintergrundfarbe (wird nicht benutzt: transparent und Hintergrund bleiben schwarz)
  r.u8();
  if (sw <= 0 || sh <= 0 || sw > 4096 || sh > 4096 || (long long)sw * sh > 8000000) { err = "GIF zu gross"; return false; }
  std::vector<uint8_t> gct;
  if (flags & 0x80) {
    const size_t cnt = (size_t)1 << ((flags & 7) + 1);
    if (!r.ok(cnt * 3)) { err = "GIF abgeschnitten"; return false; }
    gct.assign(d + r.pos, d + r.pos + cnt * 3);
    r.pos += cnt * 3;
  }
  const size_t cpx = (size_t)sw * sh;
  std::vector<uint8_t> canvas(cpx * 3, 0), saved;
  const int msd = std::max(1, std::max(max_side, 1));
  const int big = std::max(sw, sh);
  const int dw = big > msd ? std::max(1, (int)((long long)sw * msd / big)) : sw;
  const int dh = big > msd ? std::max(1, (int)((long long)sh * msd / big)) : sh;
  struct Fr { std::vector<uint8_t> rgb; int delay_ms; };
  std::vector<Fr> frames;
  int gc_delay = 10, gc_trans = -1, gc_disp = 0;
  const size_t kMaxRaw = 600;
  while (r.ok(1)) {
    const int b = r.u8();
    if (b == 0x3B) break;
    if (b == 0x21) {  // Erweiterung
      const int label = r.u8();
      if (label == 0xF9) {
        std::vector<uint8_t> blk;
        if (!read_subblocks(r, blk)) { err = "GIF abgeschnitten"; return false; }
        if (blk.size() >= 4) {
          gc_disp = (blk[0] >> 2) & 7;
          gc_trans = (blk[0] & 1) ? blk[3] : -1;
          gc_delay = (blk[1] | (blk[2] << 8)) * 10;
          if (gc_delay < 20) gc_delay = 100;  // 0 und 1 Hundertstel zeigen Browser wie 10 Hundertstel
        }
      } else {
        std::vector<uint8_t> skip;
        if (!read_subblocks(r, skip)) { err = "GIF abgeschnitten"; return false; }
      }
      continue;
    }
    if (b != 0x2C) { err = "GIF beschaedigt"; return false; }
    const int ix = r.u16(), iy = r.u16(), iw = r.u16(), ih = r.u16(), pf = r.u8();
    if (pf < 0 || iw < 0 || ih < 0) { err = "GIF abgeschnitten"; return false; }
    std::vector<uint8_t> lct;
    if (pf & 0x80) {
      const size_t cnt = (size_t)1 << ((pf & 7) + 1);
      if (!r.ok(cnt * 3)) { err = "GIF abgeschnitten"; return false; }
      lct.assign(d + r.pos, d + r.pos + cnt * 3);
      r.pos += cnt * 3;
    }
    const std::vector<uint8_t> &pal = (pf & 0x80) ? lct : gct;
    const int mc = r.u8();
    std::vector<uint8_t> comp, idx;
    if (!read_subblocks(r, comp)) { err = "GIF abgeschnitten"; return false; }
    if (!lzw_decode(comp, mc, (size_t)iw * ih, idx)) { err = "GIF-Daten fehlerhaft"; return false; }
    idx.resize((size_t)iw * ih, 0);
    if (frames.size() >= kMaxRaw) { err = "zu viele Bilder im GIF"; return false; }
    if (gc_disp == 3) saved = canvas;
    // Zeilenfolge (Interlace: Durchgaenge 0, 4, 2, 1 mit Schritt 8, 8, 4, 2)
    std::vector<int> rows((size_t)ih);
    if (pf & 0x40) {
      int k = 0;
      static const int start[4] = {0, 4, 2, 1}, step[4] = {8, 8, 4, 2};
      for (int p = 0; p < 4; p++)
        for (int y = start[p]; y < ih; y += step[p]) rows[(size_t)k++] = y;
    } else {
      for (int y = 0; y < ih; y++) rows[(size_t)y] = y;
    }
    for (int k = 0; k < ih; k++) {
      const int y = iy + rows[(size_t)k];
      if (y < 0 || y >= sh) continue;
      for (int x = 0; x < iw; x++) {
        const int cx = ix + x;
        if (cx < 0 || cx >= sw) continue;
        const int c = idx[(size_t)k * iw + x];
        if (c == gc_trans) continue;
        if ((size_t)c * 3 + 2 >= pal.size()) continue;
        uint8_t *q = &canvas[((size_t)y * sw + cx) * 3];
        q[0] = pal[(size_t)c * 3]; q[1] = pal[(size_t)c * 3 + 1]; q[2] = pal[(size_t)c * 3 + 2];
      }
    }
    Fr f;
    f.delay_ms = gc_delay;
    f.rgb.resize((size_t)dw * dh * 3);
    if (dw == sw && dh == sh) f.rgb = canvas; else box_scale(canvas.data(), sw, sh, dw, dh, f.rgb.data());
    frames.push_back(std::move(f));
    // Entsorgung fuer das naechste Bild
    if (gc_disp == 2) {
      for (int y = std::max(0, iy); y < std::min(sh, iy + ih); y++)
        for (int x = std::max(0, ix); x < std::min(sw, ix + iw); x++) memset(&canvas[((size_t)y * sw + x) * 3], 0, 3);
    } else if (gc_disp == 3 && saved.size() == canvas.size()) {
      canvas = saved;
    }
    gc_delay = 10; gc_trans = -1; gc_disp = 0;
  }
  if (frames.empty()) { err = "kein Bild im GIF"; return false; }
  // zu viele Bilder: gleichmaessig ausduennen, Anzeigedauer erhalten
  const int mf = std::max(1, max_frames);
  const size_t step = (frames.size() + (size_t)mf - 1) / (size_t)mf;
  out.w = dw;
  out.h = dh;
  for (size_t i = 0; i < frames.size(); i += step) {
    int sum = 0;
    for (size_t j = i; j < std::min(frames.size(), i + step); j++) sum += frames[j].delay_ms;
    out.delay_ms.push_back((uint16_t)std::min(sum, 60000));
    out.rgb.insert(out.rgb.end(), frames[i].rgb.begin(), frames[i].rgb.end());
  }
  return true;
}

}  // namespace bild
}  // namespace cube
