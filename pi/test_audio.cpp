// Test: UDP-Tonempfang (Paketformat, Verzoegerung, Ein/Aus, Zustand, Analyse).
#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

#include "pi_audio.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

static int g_sock = -1;
static sockaddr_in g_to;
static void open_sender(int port) {
  g_sock = socket(AF_INET, SOCK_DGRAM, 0);
  g_to = {};
  g_to.sin_family = AF_INET;
  g_to.sin_port = htons((uint16_t)port);
  inet_pton(AF_INET, "127.0.0.1", &g_to.sin_addr);
}
static void send_raw(const void *d, size_t n) { sendto(g_sock, d, n, 0, (sockaddr *)&g_to, sizeof g_to); }
static void send_samples(const int16_t *s, int n, const char *magic = "AUD1") {
  std::vector<uint8_t> b(4 + 2 * (size_t)n);
  memcpy(b.data(), magic, 4);
  for (int i = 0; i < n; i++) { b[4 + 2 * i] = (uint8_t)(s[i] & 255); b[5 + 2 * i] = (uint8_t)((s[i] >> 8) & 255); }
  send_raw(b.data(), b.size());
}
static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main() {
  const int port = 18211;
  piaudio::UdpAudio a;
  std::string err;
  CHECK(a.start(port, 0, err));
  piaudio::UdpAudio a2;
  CHECK(!a2.start(port, 0, err));  // Port belegt: Fehlertext statt zweiter Empfaenger
  CHECK(err.find("18211") != std::string::npos);
  open_sender(port);
  cube::Inputs in;
  CHECK(a.state() == 1);  // wartet

  // fremde Pakete werden ignoriert
  send_raw("hallo", 5);
  { int16_t s[320] = {}; send_samples(s, 320, "XXXX"); }
  sleep_ms(50);
  CHECK(a.packets() == 0);

  // 1,5 s Takt von 124 BPM in 20-ms-Paketen
  cube::AudioSim sim(3);
  for (int i = 0; i < 75; i++) {
    int16_t s[320];
    sim.generate(s, 320);
    send_samples(s, 320);
  }
  sleep_ms(100);
  a.fill(in);
  printf("Pakete %ld, Analysen %d, Lautstaerke %.2f, Zustand %d\n", a.packets(), a.analyses(), in.level, a.state());
  CHECK(a.packets() == 75);
  CHECK(a.state() == 2);
  CHECK(a.analyses() > 60);
  CHECK(in.level > 0.01f);
  float bsum = 0;
  for (int b = 0; b < 16; b++) bsum += in.bands[b];
  CHECK(bsum > 0.1f);

  // ohne Strom wird es ruhig
  sleep_ms(1100);
  CHECK(a.state() == 1);
  a.fill(in);
  CHECK(in.level == 0.0f);

  // ausschalten: Pakete werden verworfen, Zustand 0
  a.set_enabled(false);
  CHECK(a.state() == 0);
  { int16_t s[320] = {}; send_samples(s, 320); }
  sleep_ms(50);
  const int an0 = a.analyses();
  a.fill(in);
  CHECK(a.analyses() == an0);
  a.set_enabled(true);
  CHECK(a.state() == 1 || a.state() == 2);

  // Verzoegerung: erst nach 300 ms in der Analyse
  piaudio::UdpAudio d;
  CHECK(d.start(port + 1, 300, err));
  open_sender(port + 1);
  for (int i = 0; i < 20; i++) { int16_t s[320]; sim.generate(s, 320); send_samples(s, 320); }
  sleep_ms(60);
  d.fill(in);
  CHECK(d.analyses() == 0);
  sleep_ms(300);
  d.fill(in);
  CHECK(d.analyses() > 10);

  printf(g_fail ? "%d FEHLER\n" : "test_audio: alles ok\n", g_fail);
  close(g_sock);
  return g_fail ? 1 : 0;
}
