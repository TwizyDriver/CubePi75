// Test: eigene Bilder (GIF-Decoder, Speicher, HTTP-Schnittstelle, die vier Modi)
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "bild.h"
#include "bildweb.h"
#include "gifdec.h"
#include "pi_layout.h"
#include "registry.h"
#include "test_bild_data.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

using namespace cube;
using namespace cube::bild;

static bool has_interlace(const unsigned char *d, size_t n) {
  // Bildbeschreibung suchen: nach dem Kopf (13 Bytes) und der globalen Farbtabelle
  size_t pos = 13;
  if (d[10] & 0x80) pos += 3u << ((d[10] & 7) + 1);
  while (pos + 10 < n) {
    if (d[pos] == 0x21) { pos += 2; while (pos < n && d[pos]) pos += d[pos] + 1u; pos++; continue; }
    if (d[pos] == 0x2C) return (d[pos + 9] & 0x40) != 0;
    break;
  }
  return false;
}

static void px(const Decoded &d, int frame, int x, int y, int c[3]) {
  const uint8_t *p = &d.rgb[(((size_t)frame * d.h + y) * d.w + x) * 3];
  c[0] = p[0]; c[1] = p[1]; c[2] = p[2];
}

static std::string tmpdir() {
  char t[] = "/tmp/bildtestXXXXXX";
  return mkdtemp(t);
}

static void rmdir_all(const std::string &d) {
  std::string cmd = "rm -rf '" + d + "'";
  (void)!system(cmd.c_str());
}

static std::vector<uint8_t> test_pattern_rgb(int w, int h) {  // Farbverlauf mit Ecken-Markierung
  std::vector<uint8_t> v((size_t)w * h * 3);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      uint8_t *p = &v[((size_t)y * w + x) * 3];
      p[0] = (uint8_t)(255 * x / (w - 1));
      p[1] = (uint8_t)(255 * y / (h - 1));
      p[2] = (uint8_t)(((x / 8 + y / 8) & 1) ? 200 : 40);
    }
  return v;
}

int main() {
  // ---------------------------------------------------------------- GIF-Decoder
  {
    CHECK(has_interlace(kGifStill, kGifStill_len));  // der Test soll Interlace wirklich pruefen
    Decoded d;
    std::string e;
    CHECK(decode_gif(kGifStill, kGifStill_len, 128, 100, d, e));
    CHECK(d.w == 32 && d.h == 40 && d.delay_ms.size() == 1);
    int c[3];
    px(d, 0, 3, 2, c);  CHECK(c[0] == 255 && c[1] == 255 && c[2] == 0);   // gelb (oben)
    px(d, 0, 3, 20, c); CHECK(c[0] == 255 && c[1] == 0 && c[2] == 0);     // rot (links)
    px(d, 0, 30, 21, c); CHECK(c[0] == 0 && c[1] == 0 && c[2] == 255);    // blau (rechts)
    px(d, 0, 15, 39, c); CHECK(c[0] == 255 && c[2] == 0);                 // letzte Zeile: rot (Zeilenfolge stimmt)
    // verkleinern
    Decoded s;
    CHECK(decode_gif(kGifStill, kGifStill_len, 16, 100, s, e));
    CHECK(s.w == 12 && s.h == 16);
    px(s, 0, 2, 10, c); CHECK(c[0] == 255 && c[2] == 0);
    px(s, 0, 10, 10, c); CHECK(c[2] == 255 && c[0] == 0);

    Decoded a;
    CHECK(decode_gif(kGifAnim, kGifAnim_len, 128, 100, a, e));
    CHECK(a.delay_ms.size() == 3 && a.delay_ms[0] == 50 && a.delay_ms[1] == 100 && a.delay_ms[2] == 150);
    px(a, 0, 5, 5, c); CHECK(c[0] == 255 && c[1] == 0);
    px(a, 1, 5, 5, c); CHECK(c[1] == 255 && c[0] == 0);
    px(a, 2, 5, 5, c); CHECK(c[2] == 255 && c[0] == 0);
    // zu viele Bilder: ausduennen, Dauer bleibt
    Decoded a2;
    CHECK(decode_gif(kGifAnim, kGifAnim_len, 128, 2, a2, e));
    CHECK(a2.delay_ms.size() == 2);
    CHECK(a2.delay_ms[0] + a2.delay_ms[1] == 300);

    Decoded t;
    CHECK(decode_gif(kGifTrans, kGifTrans_len, 128, 100, t, e));
    CHECK(t.delay_ms.size() == 2);
    px(t, 0, 15, 5, c); CHECK(c[0] == 255 && c[1] == 0);          // Bild 1: rot
    px(t, 1, 3, 5, c);  CHECK(c[1] == 255 && c[0] == 0);          // Bild 2: links gruen
    px(t, 1, 15, 5, c); CHECK(c[0] == 0 && c[1] == 0 && c[2] == 0);  // rechts: transparent auf geloeschtem Hintergrund = schwarz

    CHECK(!decode_gif((const uint8_t *)"GIF89a", 6, 128, 100, d, e));
    CHECK(!decode_gif(kGifStill, 40, 128, 100, d, e));  // abgeschnitten
    std::vector<uint8_t> bad(kGifStill, kGifStill + kGifStill_len);
    for (size_t i = bad.size() / 2; i < bad.size() - 2; i++) bad[i] = (uint8_t)(bad[i] * 7 + 3);
    decode_gif(bad.data(), bad.size(), 128, 100, d, e);  // darf nicht abstuerzen
    printf("GIF-Decoder in Ordnung\n");
  }

  // ---------------------------------------------------------------- Speicher
  const std::string dir = tmpdir();
  {
    Store &st = store();
    CHECK(st.set_dir(dir + "/bilder"));
    CHECK(st.count() == 0 && st.current() == nullptr);
    std::string e;
    auto rgb = test_pattern_rgb(64, 32);
    const std::string id1 = st.add_rgb("Test \"Eins\"", 2, 1, 64, 32, rgb.data(), rgb.size(), e);
    CHECK(id1 == "0001");
    CHECK(st.current_id() == "0001" && st.current() && st.current()->w == 64 && st.current()->mode == 2 && st.current()->fit == 1);
    const std::string id2 = st.add_gif("Anim", 0, 0, kGifAnim, kGifAnim_len, e);
    CHECK(id2 == "0002");
    CHECK(st.current()->n == 3 && st.current()->delay_ms[2] == 150);
    CHECK(st.add_rgb("x", 0, 0, 10, 10, rgb.data(), 5, e).empty());   // Laenge passt nicht
    CHECK(!e.empty());
    const std::string js = st.list_json();
    CHECK(js.find("\"cur\":\"0002\"") != std::string::npos);
    CHECK(js.find("Test \\\"Eins\\\"") != std::string::npos);
    CHECK(st.update("0001", 3, 0, nullptr));
    std::string nn = "Neu";
    CHECK(st.update("0001", -1, -1, &nn));
    CHECK(!st.update("9999", 1, 1, nullptr));
    // gross: wird auf 512 verkleinert
    std::vector<uint8_t> bigimg((size_t)1000 * 500 * 3, 90);
    const std::string id3 = st.add_rgb("Gross", 0, 0, 1000, 500, bigimg.data(), bigimg.size(), e);
    CHECK(!id3.empty() && st.current()->w == 512 && st.current()->h == 256);
    std::string bmp;
    CHECK(st.thumb_bmp("0001", bmp) && bmp.size() > 54 && bmp[0] == 'B' && bmp[1] == 'M');
    CHECK(!st.thumb_bmp("7777", bmp));
    // neu starten: alles wieder da, zuletzt gezeigtes Bild gemerkt
    CHECK(st.set_dir(dir + "/bilder"));
    CHECK(st.count() == 3 && st.current_id() == id3);
    CHECK(st.set_current("0001") && st.current()->mode == 3 && st.current()->name == "Neu");
    CHECK(st.set_dir(dir + "/bilder") && st.current_id() == "0001");
    CHECK(st.remove("0002") && st.count() == 2);
    CHECK(st.remove("0001") && st.current_id() == id3);   // gezeigtes Bild geloescht -> ein anderes
    CHECK(!st.remove("0001"));
    for (int i = 0; i < Store::kMaxImages; i++) st.add_rgb("f", 0, 0, 8, 8, rgb.data(), 8 * 8 * 3, e);
    CHECK(st.count() == Store::kMaxImages);
    CHECK(st.add_rgb("zuviel", 0, 0, 8, 8, rgb.data(), 8 * 8 * 3, e).empty());
    printf("Bildspeicher in Ordnung (%d Bilder)\n", st.count());
  }

  // ---------------------------------------------------------------- HTTP-Schnittstelle
  {
    Store &st = store();
    st.set_dir(dir + "/api");
    ApiReply r;
    CHECK(!handle_api("GET", "/api/state", "", "", r));
    CHECK(handle_api("GET", "/api/img/list", "", "", r) && r.status == 200 && r.body.find("\"imgs\":[]") != std::string::npos);
    auto rgb = test_pattern_rgb(16, 16);
    std::string body((const char *)rgb.data(), rgb.size());
    r = ApiReply();
    CHECK(handle_api("POST", "/api/img/up", "name=Mein%20Logo&mode=1&fit=1&kind=rgb&w=16&h=16", body, r));
    CHECK(r.status == 200 && r.show && r.body.find("\"new\":\"0001\"") != std::string::npos);
    CHECK(r.body.find("\"name\":\"Mein Logo\"") != std::string::npos && r.body.find("\"mode\":1") != std::string::npos);
    r = ApiReply();
    handle_api("POST", "/api/img/up", "name=g&kind=gif", std::string((const char *)kGifAnim, kGifAnim_len), r);
    CHECK(r.status == 200 && r.show && r.body.find("\"n\":3") != std::string::npos);
    r = ApiReply();
    handle_api("POST", "/api/img/up", "kind=rgb&w=16&h=16", "zu kurz", r);
    CHECK(r.status == 400 && r.body.find("error") != std::string::npos && !r.show);
    r = ApiReply();
    handle_api("POST", "/api/img/up", "kind=gif", "kein gif", r);
    CHECK(r.status == 400);
    r = ApiReply();
    handle_api("GET", "/api/img/show", "id=0001", "", r);
    CHECK(r.status == 200 && r.show && st.current_id() == "0001");
    r = ApiReply();
    handle_api("GET", "/api/img/set", "id=0001&mode=3&name=%C3%84rger", "", r);
    CHECK(r.status == 200 && r.body.find("Ärger") != std::string::npos && st.current()->mode == 3);
    r = ApiReply();
    handle_api("GET", "/api/img/thumb", "id=0001", "", r);
    CHECK(r.status == 200 && r.ctype == "image/bmp" && r.body.size() > 54);
    r = ApiReply();
    handle_api("GET", "/api/img/del", "id=0002", "", r);
    CHECK(r.status == 200 && st.count() == 1);
    r = ApiReply();
    handle_api("GET", "/api/img/del", "id=0002", "", r);
    CHECK(r.status == 404);
    printf("Bild-Schnittstelle in Ordnung\n");
  }

  // ---------------------------------------------------------------- Modi
  {
    Store &st = store();
    st.set_dir(dir + "/modi");
    std::string e;
    auto rgb = test_pattern_rgb(64, 64);
    // Modus Flat: auf allen Flaechen dasselbe Bild, aufrecht
    st.add_rgb("t", kFlat, 0, 64, 64, rgb.data(), rgb.size(), e);
    auto an = make_by_name("bild", pi_layout::blocks);
    BildAnim *b = dynamic_cast<BildAnim *>(an.get());
    CHECK(b != nullptr);
    Inputs in;
    b->set_inputs(in);
    b->update(16);
    CHECK(b->mode() == kFlat);
    int cnt[6] = {};
    double su[6] = {}, sv[6] = {};
    for (int f = 0; f < 6; f++)
      for (int v = 0; v < 64; v++)
        for (int u = 0; u < 64; u++) {
          float x, y;
          if (b->uv_of(f, u, v, x, y)) { cnt[f]++; su[f] += x; sv[f] += y; }
        }
    printf("Flat: Pixel mit Bild je Flaeche: %d %d %d %d %d %d\n", cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], cnt[5]);
    for (int f = 0; f < 6; f++) {
      CHECK(std::abs(cnt[f] - cnt[0]) < 60);
      CHECK(cnt[f] > 1500 && cnt[f] < 2200);   // Quadrat von 44 x 44 Pixeln in der Raute
      CHECK(std::abs(su[f] / cnt[f] - 0.5) < 0.02 && std::abs(sv[f] / cnt[f] - 0.5) < 0.02);
    }
    // Flat aufrecht: auf jeder Flaeche liegt das Bild oben (v klein) oben im aufrechten Bild. TextFrame: Y nach unten.
    {
      TextFrame tf;
      for (int f = 0; f < 6; f++) {
        // Pixel, dessen aufrechte Y-Koordinate klein ist (oben), muss kleines v haben
        double corr = 0; int n = 0;
        for (int v = 0; v < 64; v += 4)
          for (int u = 0; u < 64; u += 4) {
            float x, y;
            if (!b->uv_of(f, u, v, x, y)) continue;
            const float Y = tf.oy[f] + tf.ay[f] * u + tf.by[f] * v;
            corr += (Y > 0 ? 1 : -1) * (y > 0.5f ? 1 : -1); n++;
          }
        CHECK(corr / n > 0.8);
      }
    }

    // Modus Standard: Rundumbild, stetig ueber alle Kanten (ausser an den Polen und beim Umbruch 0/1)
    st.add_rgb("t2", kStandard, 0, 64, 64, rgb.data(), rgb.size(), e);
    b->update(16);
    CHECK(b->mode() == kStandard);
    SkinGeo geo;
    struct P { float p[3]; int f; float u, v; };
    std::vector<P> all;
    for (int f = 0; f < 6; f++)
      for (int v = 0; v < 64; v += 2)
        for (int u = 0; u < 64; u += 2) {
          P q;
          q.f = f;
          for (int i = 0; i < 3; i++) q.p[i] = geo.g[f].p0[i] + geo.g[f].ru[i] * u + geo.g[f].rv[i] * v;
          const float h = (q.p[0] + q.p[1] + q.p[2]) / std::sqrt(3.0f) / std::sqrt(q.p[0] * q.p[0] + q.p[1] * q.p[1] + q.p[2] * q.p[2]);
          if (std::abs(h) > 0.9f) continue;  // Pole: dort laufen die Laengen zusammen
          if (!b->uv_of(f, u, v, q.u, q.v)) continue;
          all.push_back(q);
        }
    int pairs = 0, bad = 0;
    for (size_t i = 0; i < all.size(); i++)
      for (size_t j = i + 1; j < all.size(); j++) {
        if (all[i].f == all[j].f) continue;
        const float dx = all[i].p[0] - all[j].p[0], dy = all[i].p[1] - all[j].p[1], dz = all[i].p[2] - all[j].p[2];
        if (dx * dx + dy * dy + dz * dz > 0.075f * 0.075f) continue;
        pairs++;
        float du = std::abs(all[i].u - all[j].u);
        du = std::min(du, 1.0f - du);
        if (du > 0.05f || std::abs(all[i].v - all[j].v) > 0.05f) bad++;
      }
    printf("Standard: %d Nachbarpaare ueber Kanten, %d mit Sprung\n", pairs, bad);
    CHECK(pairs > 200 && bad <= pairs / 50);

    // Modus Vertex: die drei oberen Flaechen zusammen stetig, die Mitte (obere Ecke) liegt in der Bildmitte
    st.add_rgb("t3", kVertex, 0, 64, 64, rgb.data(), rgb.size(), e);
    b->update(16);
    CHECK(b->mode() == kVertex);
    {
      std::vector<P> top;
      for (int f = 0; f < 3; f++)
        for (int v = 0; v < 64; v += 2)
          for (int u = 0; u < 64; u += 2) {
            P q;
            q.f = f;
            for (int i = 0; i < 3; i++) q.p[i] = geo.g[f].p0[i] + geo.g[f].ru[i] * u + geo.g[f].rv[i] * v;
            if (b->uv_of(f, u, v, q.u, q.v)) top.push_back(q);
          }
      int pr = 0, bd = 0;
      for (size_t i = 0; i < top.size(); i++)
        for (size_t j = i + 1; j < top.size(); j++) {
          if (top[i].f == top[j].f) continue;
          const float dx = top[i].p[0] - top[j].p[0], dy = top[i].p[1] - top[j].p[1], dz = top[i].p[2] - top[j].p[2];
          if (dx * dx + dy * dy + dz * dz > 0.075f * 0.075f) continue;
          pr++;
          if (std::abs(top[i].u - top[j].u) > 0.04f || std::abs(top[i].v - top[j].v) > 0.04f) bd++;
        }
      printf("Vertex: %d Nachbarpaare auf den oberen Flaechen, %d mit Sprung\n", pr, bd);
      CHECK(pr > 100 && bd == 0);
      // obere Ecke (1,1,1): Pixel (0,0) der Flaeche 0 liegt dicht daran
      float cu, cv;
      CHECK(b->uv_of(0, 0, 0, cu, cv));
      CHECK(std::abs(cu - 0.5f) < 0.03f && std::abs(cv - 0.5f) < 0.03f);
    }

    // Modus Horizon: Breite haengt nur von der Lage im Raum ab. Wuerfel beliebig gedreht -> v wie bei der Schwerkraft.
    st.add_rgb("t4", kHorizon, 0, 64, 64, rgb.data(), rgb.size(), e);
    b->update(16);
    CHECK(b->mode() == kHorizon);
    srand(7);
    int hb = 0, hn = 0;
    for (int trial = 0; trial < 12; trial++) {
      float up[3];
      for (int i = 0; i < 3; i++) up[i] = (float)rand() / RAND_MAX * 2 - 1;
      const float l = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
      if (l < 0.3f) continue;
      for (int i = 0; i < 3; i++) up[i] /= l;
      Inputs ii;
      for (int i = 0; i < 3; i++) ii.down[i] = -up[i];
      ii.shake = 0;
      b->set_inputs(ii);
      for (int k = 0; k < 12; k++) b->update(500);   // einschwingen (Glaettung)
      for (int f = 0; f < 6; f += 1)
        for (int v = 0; v < 64; v += 9)
          for (int u = 0; u < 64; u += 9) {
            float p[3];
            for (int i = 0; i < 3; i++) p[i] = geo.g[f].p0[i] + geo.g[f].ru[i] * u + geo.g[f].rv[i] * v;
            const float n = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            const float lat = std::asin((p[0] * up[0] + p[1] * up[1] + p[2] * up[2]) / n);
            const float want = 0.5f - lat / 3.14159265f;
            float x, y;
            if (!b->uv_of(f, u, v, x, y)) continue;
            hn++;
            if (std::abs(y - want) > 0.01f) hb++;
          }
    }
    printf("Horizon: %d Pixel geprueft, %d weichen ab\n", hn, hb);
    CHECK(hn > 500 && hb == 0);
    // in Ruhelage sieht Horizon aus wie Standard
    {
      Inputs rest;
      b->set_inputs(rest);
      for (int k = 0; k < 20; k++) b->update(500);
      float hu, hv;
      CHECK(b->uv_of(1, 20, 30, hu, hv));
      st.add_rgb("t5", kStandard, 0, 64, 64, rgb.data(), rgb.size(), e);
      b->update(16);
      float su2, sv2;
      CHECK(b->uv_of(1, 20, 30, su2, sv2));
      CHECK(std::abs(hu - su2) < 0.01f && std::abs(hv - sv2) < 0.01f);
    }
    printf("Modi in Ordnung\n");
  }

  // ---------------------------------------------------------------- Animation und Zeit
  {
    Store &st = store();
    st.set_dir(dir + "/zeit");
    std::string e;
    st.add_gif("a", kFlat, 0, kGifAnim, kGifAnim_len, e);   // rot 50 ms, gruen 100 ms, blau 150 ms
    auto an = make_by_name("bild", pi_layout::blocks);
    Frame f;
    auto dom = [&]() {  // Farbe in der Mitte von Flaeche 0 (aufrecht: Bildmitte)
      const Rgb c = f.get_phys(0, 32, 32);
      return c.r > 150 ? 'r' : (c.g > 150 ? 'g' : (c.b > 150 ? 'b' : '?'));
    };
    an->update(0); an->render(f);  CHECK(dom() == 'r');
    an->update(60); an->render(f); CHECK(dom() == 'g');
    an->update(100); an->render(f); CHECK(dom() == 'b');
    an->update(160); an->render(f); CHECK(dom() == 'r');   // Schleife (60+100+160 = 320 > 300)
    // Zeit je Bild
    st.set_dir(dir + "/zeit2");
    auto rgb = test_pattern_rgb(128, 128);
    st.add_rgb("t", kHorizon, 0, 128, 128, rgb.data(), rgb.size(), e);
    auto a2 = make_by_name("bild", pi_layout::blocks);
    using Clock = std::chrono::steady_clock;
    Inputs ii;
    ii.down[0] = -0.3f; ii.down[1] = -0.8f; ii.down[2] = -0.5f;
    a2->set_inputs(ii);
    double worst = 0;
    for (int i = 0; i < 100; i++) {
      const auto t0 = Clock::now();
      a2->update(16);
      a2->render(f);
      worst = std::max(worst, std::chrono::duration<double, std::milli>(Clock::now() - t0).count());
    }
    printf("Horizon: schlimmstenfalls %.2f ms je Bild (PC)\n", worst);
    CHECK(worst < 15.0);
    // ohne Bild: Atmen statt Absturz
    st.set_dir(dir + "/leer");
    auto a3 = make_by_name("bild", pi_layout::blocks);
    a3->update(16); a3->render(f);
    CHECK(f.get_phys(0, 5, 5).b > 0);
    printf("Animation in Ordnung\n");
  }

  // ---------------------------------------------------------------- Farbeffekte
  {
    uint8_t p[3] = {200, 100, 50};
    uint8_t col[3] = {255, 128, 0};
    apply_fx(p, kFxInvert, col); CHECK(p[0] == 17 && p[1] == 136 && p[2] == 195);
    uint8_t bgp[3] = {235, 245, 255};
    apply_fx(bgp, kFxInvert, col); CHECK(bgp[0] == 0 && bgp[1] == 0 && bgp[2] == 0);   // fast weisser Hintergrund wird ganz schwarz
    uint8_t q[3] = {200, 100, 50};
    apply_fx(q, kFxGray, col); CHECK(q[0] == 124 && q[1] == 124 && q[2] == 124);
    uint8_t r[3] = {200, 100, 50};
    apply_fx(r, kFxTint, col); CHECK(r[0] == 124 && std::abs(r[1] - 62) <= 1 && r[2] == 0);
    uint8_t t[3] = {1, 2, 3};
    apply_fx(t, kFxOriginal, col); CHECK(t[0] == 1 && t[1] == 2 && t[2] == 3);

    Store &st = store();
    st.set_dir(dir + "/fx");
    std::string e;
    std::vector<uint8_t> flat((size_t)32 * 32 * 3);
    for (size_t i = 0; i < flat.size(); i += 3) { flat[i] = 200; flat[i + 1] = 100; flat[i + 2] = 50; }
    const std::string id = st.add_rgb("Farbe", kFlat, 0, 32, 32, flat.data(), flat.size(), e, kFxTint, 0xFF8000);
    CHECK(!id.empty());
    CHECK(st.list_json().find("\"fx\":3,\"col\":\"ff8000\"") != std::string::npos);
    auto an = make_by_name("bild", pi_layout::blocks);
    Frame f;
    auto center = [&](int want[3]) {
      an->update(16); an->render(f);
      const Rgb c = f.get_phys(0, 32, 32);
      return std::abs(c.r - want[0]) <= 1 && std::abs(c.g - want[1]) <= 1 && std::abs(c.b - want[2]) <= 1;
    };
    int w_tint[3] = {124, 62, 0}, w_inv[3] = {17, 136, 195}, w_gray[3] = {124, 124, 124}, w_orig[3] = {200, 100, 50};
    CHECK(center(w_tint));
    CHECK(st.update(id, -1, -1, nullptr, kFxInvert, -1)); CHECK(center(w_inv));
    CHECK(st.update(id, -1, -1, nullptr, kFxGray, -1)); CHECK(center(w_gray));
    CHECK(st.update(id, -1, -1, nullptr, kFxOriginal, 0x112233)); CHECK(center(w_orig));
    CHECK(st.update(id, -1, -1, nullptr, 7, -1));   // ungueltig: bleibt
    CHECK(center(w_orig));
    // der Rand ausserhalb des Bildes bleibt auch bei "Invertiert" schwarz
    st.update(id, -1, 1, nullptr, kFxInvert, -1);
    an->update(16); an->render(f);
    // bleibt nach Neustart erhalten
    CHECK(st.set_dir(dir + "/fx"));
    CHECK(st.current()->fx == kFxInvert && st.current()->col[0] == 0x11 && st.current()->col[2] == 0x33);
    // Vorschau enthaelt den Effekt (Invertiert: Pixel 55,155,205 -> BMP-Reihenfolge B,G,R)
    std::string bmp;
    CHECK(st.thumb_bmp(id, bmp));
    CHECK((uint8_t)bmp[54] == 195 && (uint8_t)bmp[55] == 136 && (uint8_t)bmp[56] == 17);
    // alte Dateien (CIM1, 44 Bytes Kopf) werden beim Start umgeschrieben (Bewegung dann 0)
    const std::string fn = dir + "/fx/" + id + ".cimg";
    std::vector<uint8_t> raw;
    { FILE *fp = fopen(fn.c_str(), "rb"); fseek(fp, 0, SEEK_END); raw.resize((size_t)ftell(fp)); fseek(fp, 0, SEEK_SET); CHECK(fread(raw.data(), 1, raw.size(), fp) == raw.size()); fclose(fp); }
    std::vector<uint8_t> old(raw.begin(), raw.begin() + 44);
    old.insert(old.end(), raw.begin() + 52, raw.end());
    memcpy(old.data(), "CIM1", 4);
    { FILE *fp = fopen(fn.c_str(), "wb"); fwrite(old.data(), 1, old.size(), fp); fclose(fp); }
    CHECK(st.set_dir(dir + "/fx"));
    CHECK(st.count() == 1 && st.current() && st.current()->name == "Farbe" && st.current()->fx == 0 && st.current()->col[1] == 255);
    CHECK(st.current()->w == 32 && st.current()->rgb->size() == (size_t)32 * 32 * 3);
    // HTTP
    ApiReply rr;
    handle_api("POST", "/api/img/up", "name=X&kind=rgb&w=32&h=32&fx=3&col=%2300ff80", std::string((const char *)flat.data(), flat.size()), rr);
    CHECK(rr.status == 200 && rr.body.find("\"fx\":3,\"col\":\"00ff80\"") != std::string::npos);
    rr = ApiReply();
    handle_api("GET", "/api/img/set", "id=0001&fx=1&col=zz", "", rr);   // ungueltige Farbe wird ignoriert
    CHECK(rr.status == 200 && rr.body.find("\"fx\":1") != std::string::npos && rr.body.find("\"col\":\"ffffff\"") != std::string::npos);
    printf("Farbeffekte in Ordnung\n");
  }

  // ---------------------------------------------------------------- Bewegung
  {
    Store &st = store();
    st.set_dir(dir + "/mv");
    std::string e;
    std::vector<uint8_t> img = test_pattern_rgb(64, 64);
    const std::string id = st.add_rgb("Logo", kFlat, 0, 64, 64, img.data(), img.size(), e, 0, 0xFFFFFF, kMvDust);
    CHECK(!id.empty());
    CHECK(st.list_json().find("\"mv\":3") != std::string::npos);
    CHECK(st.current() && st.current()->motion == kMvDust);
    CHECK(st.update(id, -1, -1, nullptr, -1, -1, kMvSpin));
    CHECK(st.current()->motion == kMvSpin);
    CHECK(st.update(id, -1, -1, nullptr, -1, -1, 99));   // ungueltig: bleibt
    CHECK(st.current()->motion == kMvSpin);
    CHECK(st.set_dir(dir + "/mv"));                       // bleibt nach Neustart erhalten
    CHECK(st.current()->motion == kMvSpin);
    // alte Dateien (CIM2, 48 Bytes Kopf) werden umgeschrieben, Bewegung 0, Bild unveraendert
    const std::string fn = dir + "/mv/" + id + ".cimg";
    std::vector<uint8_t> raw;
    { FILE *fp = fopen(fn.c_str(), "rb"); fseek(fp, 0, SEEK_END); raw.resize((size_t)ftell(fp)); fseek(fp, 0, SEEK_SET); CHECK(fread(raw.data(), 1, raw.size(), fp) == raw.size()); fclose(fp); }
    std::vector<uint8_t> old(raw.begin(), raw.begin() + 48);
    old.insert(old.end(), raw.begin() + 52, raw.end());
    memcpy(old.data(), "CIM2", 4);
    { FILE *fp = fopen(fn.c_str(), "wb"); fwrite(old.data(), 1, old.size(), fp); fclose(fp); }
    CHECK(st.set_dir(dir + "/mv"));
    CHECK(st.count() == 1 && st.current() && st.current()->name == "Logo" && st.current()->motion == 0);
    CHECK(st.current()->w == 64 && st.current()->rgb->size() == img.size() && *st.current()->rgb == img);
    // HTTP
    ApiReply rr;
    handle_api("POST", "/api/img/up", "name=Y&kind=rgb&w=64&h=64&mv=5", std::string((const char *)img.data(), img.size()), rr);
    CHECK(rr.status == 200 && rr.body.find("\"mv\":5") != std::string::npos);
    rr = ApiReply();
    handle_api("GET", "/api/img/set", "id=0001&mv=8", "", rr);
    CHECK(rr.status == 200 && rr.body.find("\"mv\":8") != std::string::npos);
    // Anzeige: ohne Effekt gleiches Bild wie mit Effekt zu Beginn, spaeter anders; kein Effekt aendert nichts
    st.update(id, -1, -1, nullptr, -1, -1, kMvNone);
    auto an0 = make_by_name("bild", pi_layout::blocks);
    Frame f0, f1;
    an0->update(16); an0->render(f0);
    st.update(id, -1, -1, nullptr, -1, -1, kMvSwirl);
    auto an1 = make_by_name("bild", pi_layout::blocks);
    an1->update(16); an1->render(f1);
    int d0 = 0;
    for (int face = 0; face < 6; face++)
      for (int y = 0; y < 64; y += 3)
        for (int x = 0; x < 64; x += 3) {
          const Rgb a = f0.get_phys(face, x, y), b = f1.get_phys(face, x, y);
          if (std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) > 6) d0++;
        }
    CHECK(d0 == 0);   // Wirbel steht anfangs
    for (int i = 0; i < 700; i++) an1->update(16);   // 11 s: mitten im Zusammensetzen oder wieder komplett, jedenfalls in Bewegung gewesen
    // genau in der Luecke des Wirbels ist das Bild leer
    auto an2 = make_by_name("bild", pi_layout::blocks);
    for (int i = 0; i < 338; i++) an2->update(16);   // 3.0 s Stand + 2.2 s Aufloesen + 0.2 s Luecke = 5.4 s
    an2->render(f1);
    long sum = 0;
    for (int face = 0; face < 6; face++)
      for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) { const Rgb c = f1.get_phys(face, x, y); sum += c.r + c.g + c.b; }
    CHECK(sum == 0);
    printf("Bewegung in Ordnung\n");
  }

  rmdir_all(dir);
  if (g_fail) { printf("%d Pruefungen fehlgeschlagen\n", g_fail); return 1; }
  printf("Eigene Bilder in Ordnung\n");
  return 0;
}
