// Test des Webservers ohne Panels: Anfrage-Parser, dann echter Server auf localhost mit Socket-Client.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "bild.h"
#include "pi_web.h"
#include "version.h"
#include "fwstatus.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

static std::string http(int port, const std::string &req) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a {};
  a.sin_family = AF_INET;
  a.sin_port = htons((uint16_t)port);
  inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
  if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { close(fd); return "CONNECT-FEHLER"; }
  send(fd, req.data(), req.size(), 0);
  std::string r;
  char b[1024];
  ssize_t n;
  while ((n = recv(fd, b, sizeof b, 0)) > 0) r.append(b, (size_t)n);
  close(fd);
  return r;
}

int main() {
  piweb::Request r;
  CHECK(piweb::parse_request_line("GET / HTTP/1.1\r\nHost: x\r\n\r\n", r) && r.method == "GET" && r.path == "/" && r.query.empty());
  CHECK(piweb::parse_request_line("POST /api/set?anim=3&bright=10 HTTP/1.1\r\n\r\n", r) && r.method == "POST" && r.path == "/api/set" && r.query == "anim=3&bright=10");
  CHECK(!piweb::parse_request_line("", r));
  CHECK(!piweb::parse_request_line("GET\r\n\r\n", r));
  CHECK(!piweb::parse_request_line("GET nix HTTP/1.1\r\n\r\n", r));
  CHECK(!piweb::parse_request_line("GET / FTP/1.0\r\n\r\n", r));
  CHECK(!piweb::parse_request_line("\r\n\r\n", r));

  piweb::Server s;
  std::string err;
  const int port = 18099;
  CHECK(s.start(port, {"eins", "zwei", "drei"}, err));
  piweb::Server s2;
  CHECK(!s2.start(port, {"x"}, err));  // belegt -> Fehlertext
  CHECK(!err.empty());
  s.publish(1, 77, 30, 59.5f, "Status \"x\"");

  std::string l = http(port, "GET /api/list HTTP/1.1\r\n\r\n");
  CHECK(l.find("200 OK") != std::string::npos && l.find("[\"eins\",\"zwei\",\"drei\"]") != std::string::npos);
  std::string st = http(port, "GET /api/state HTTP/1.1\r\n\r\n");
  CHECK(st.find("\"anim\":1") != std::string::npos && st.find("\"bright\":77") != std::string::npos && st.find("\"auto\":30") != std::string::npos);
  CHECK(st.find("Status \\\"x\\\"") != std::string::npos);
  CHECK(st.find("\"lid\":") != std::string::npos && st.back() == '}');
  CHECK(http(port, "GET / HTTP/1.1\r\n\r\n").find("<!doctype html>") != std::string::npos);
  CHECK(http(port, "GET /gibtsnicht HTTP/1.1\r\n\r\n").find("404") != std::string::npos);
  {
    const std::string lg = http(port, "GET /logo.svg HTTP/1.1\r\n\r\n"), fv = http(port, "GET /favicon.svg HTTP/1.1\r\n\r\n");
    CHECK(lg.find("image/svg+xml") != std::string::npos && lg.find("<svg") != std::string::npos);
    CHECK(fv.find("image/svg+xml") != std::string::npos && fv.find("<svg") != std::string::npos);
    CHECK(http(port, "GET / HTTP/1.1\r\n\r\n").find("/logo.svg") != std::string::npos);
  }
  CHECK(http(port, "muell\r\n\r\n").find("400") != std::string::npos);

  {  // andere Liste -> andere Kennung (die Webseite laedt dann die Liste neu), gleiche Liste -> gleiche Kennung
    auto lid = [](const std::string &r) { const size_t i = r.find("\"lid\":"); return i == std::string::npos ? std::string() : r.substr(i, r.find_first_of(",}", i) - i); };
    piweb::Server a, b, c2;
    CHECK(a.start(18101, {"eins", "zwei"}, err) && b.start(18102, {"eins", "zwei", "neu"}, err) && c2.start(18103, {"eins", "zwei"}, err));
    const std::string la = lid(http(18101, "GET /api/state HTTP/1.1\r\n\r\n")), lb = lid(http(18102, "GET /api/state HTTP/1.1\r\n\r\n")),
                      lc = lid(http(18103, "GET /api/state HTTP/1.1\r\n\r\n"));
    CHECK(!la.empty() && la != lb && la == lc);
  }
  {  // eigene Bilder ueber HTTP: Hochladen (gross, mehrere TCP-Pakete), Liste, Vorschau, Umschalten auf die Animation "bild"
    char tmpl[] = "/tmp/webbildXXXXXX";
    const std::string dir = mkdtemp(tmpl);
    CHECK(cube::bild::store().set_dir(dir + "/b"));
    piweb::Server bs;
    CHECK(bs.start(18110, {"eins", "bild", "drei"}, err));
    const int W = 200, Hh = 150;
    std::string px((size_t)W * Hh * 3, '\0');
    for (size_t i = 0; i < px.size(); i++) px[i] = (char)(i * 7);
    const std::string up = "POST /api/img/up?name=Test%20Bild&mode=2&kind=rgb&w=" + std::to_string(W) + "&h=" + std::to_string(Hh) +
                           " HTTP/1.1\r\nContent-Length: " + std::to_string(px.size()) + "\r\n\r\n" + px;
    const std::string ur = http(18110, up);
    CHECK(ur.find("200 OK") != std::string::npos && ur.find("\"new\":\"0001\"") != std::string::npos && ur.find("Test Bild") != std::string::npos);
    cube::WebCmd bc;
    CHECK(bs.poll(bc) && bc.anim == 1);   // hat auf "bild" (Index 1) umgeschaltet
    const std::string lr = http(18110, "GET /api/img/list HTTP/1.1\r\n\r\n");
    CHECK(lr.find("\"mode\":2") != std::string::npos && lr.find("\"w\":200") != std::string::npos);
    const std::string th = http(18110, "GET /api/img/thumb?id=0001 HTTP/1.1\r\n\r\n");
    CHECK(th.find("image/bmp") != std::string::npos && th.find("BM") != std::string::npos);
    CHECK(http(18110, "GET /api/state HTTP/1.1\r\n\r\n").find("\"img\":\"0001\"") != std::string::npos);
    CHECK(http(18110, "GET /api/img/show?id=0001 HTTP/1.1\r\n\r\n").find("200 OK") != std::string::npos);
    CHECK(bs.poll(bc) && bc.anim == 1);
    CHECK(http(18110, "GET /api/img/show?id=0099 HTTP/1.1\r\n\r\n").find("404") != std::string::npos);
    CHECK(!bs.poll(bc));
    // zu gross: abgelehnt (Content-Length, ohne den Inhalt zu senden)
    CHECK(http(18110, "POST /api/img/up?kind=gif HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n").find("413") != std::string::npos);
    // andere POSTs bleiben bei 2 KB
    CHECK(http(18110, "POST /api/set HTTP/1.1\r\nContent-Length: 5000\r\n\r\n").find("413") != std::string::npos);
    CHECK(http(18110, "GET /api/img/del?id=0001 HTTP/1.1\r\n\r\n").find("200 OK") != std::string::npos);
    std::string rm = "rm -rf '" + dir + "'";
    (void)!system(rm.c_str());
    printf("Bild-Anfragen am Webserver in Ordnung\n");
  }
  cube::WebCmd c;
  CHECK(!s.poll(c));
  http(port, "POST /api/set?next=1 HTTP/1.1\r\n\r\n");
  http(port, "POST /api/set?next=1&bright=200 HTTP/1.1\r\n\r\n");
  http(port, "POST /api/set?anim=9 HTTP/1.1\r\n\r\n");  // ausserhalb: wird verworfen
  CHECK(s.poll(c) && c.next == 2 && c.bright == 200 && c.anim == -1);
  CHECK(!s.poll(c));
  http(port, "POST /api/set?anim=2&auto=15 HTTP/1.1\r\n\r\n");
  CHECK(s.poll(c) && c.anim == 2 && c.auto_s == 15);
  CHECK(c.imu == -1);
  // IMU-Schalter: ohne Sensor -1 (Schalter ausgeblendet), dann an/aus, Auftrag kommt an, ungueltige Werte werden verworfen
  CHECK(http(port, "GET /api/state HTTP/1.1\r\n\r\n").find("\"imu\":-1") != std::string::npos);
  s.set_imu(1);
  CHECK(http(port, "GET /api/state HTTP/1.1\r\n\r\n").find("\"imu\":1") != std::string::npos);
  s.set_imu(0);
  CHECK(http(port, "GET /api/state HTTP/1.1\r\n\r\n").find("\"imu\":0") != std::string::npos);
  CHECK(http(port, "POST /api/set?imu=1 HTTP/1.1\r\n\r\n").find("\"imu\":1") != std::string::npos);  // Antwort zeigt gleich den neuen Zustand
  CHECK(s.poll(c) && c.imu == 1);
  s.set_imu(1);
  CHECK(http(port, "POST /api/set?imu=0 HTTP/1.1\r\n\r\n").find("\"imu\":0") != std::string::npos);  // laufender Betrieb: an -> aus
  CHECK(s.poll(c) && c.imu == 0);
  s.set_imu(0);
  http(port, "POST /api/set?imu=0 HTTP/1.1\r\n\r\n");
  CHECK(s.poll(c) && c.imu == 0);
  http(port, "POST /api/set?imu=1 HTTP/1.1\r\n\r\n");
  CHECK(s.poll(c) && c.imu == 1);
  http(port, "POST /api/set?imu=7 HTTP/1.1\r\n\r\n");
  CHECK(!s.poll(c));
  s.set_imu(2);
  CHECK(http(port, "GET /api/state HTTP/1.1\r\n\r\n").find("\"imu\":2") != std::string::npos);
  CHECK(http(port, "GET / HTTP/1.1\r\n\r\n").find("imub") != std::string::npos);
  // Musik-Eingang: -1 versteckt, 0 aus, 1 wartet, 2 empfaengt; Befehl audio=0/1, Antwort gleich mit neuem Zustand
  CHECK(http(port, "GET /api/state HTTP/1.1\r\n\r\n").find("\"au\":-1") != std::string::npos);
  s.set_audio(2);
  CHECK(http(port, "GET /api/state HTTP/1.1\r\n\r\n").find("\"au\":2") != std::string::npos);
  CHECK(http(port, "POST /api/set?audio=0 HTTP/1.1\r\n\r\n").find("\"au\":0") != std::string::npos);
  CHECK(s.poll(c) && c.audio == 0);
  CHECK(http(port, "POST /api/set?audio=1 HTTP/1.1\r\n\r\n").find("\"au\":1") != std::string::npos);
  CHECK(s.poll(c) && c.audio == 1);
  http(port, "POST /api/set?audio=5 HTTP/1.1\r\n\r\n");
  CHECK(!s.poll(c));
  CHECK(http(port, "GET / HTTP/1.1\r\n\r\n").find("aub") != std::string::npos);


  // Firmware: Version im Zustand, Seite, Statusdatei, Upload-Pruefungen (ohne Skript wird abgelehnt)
  {
    CHECK(http(port, "GET /api/state HTTP/1.1\r\n\r\n").find(std::string("\"ver\":\"") + cube::kVersion + "\"") != std::string::npos);
    CHECK(http(port, "GET /firmware HTTP/1.1\r\n\r\n").find("Firmware") != std::string::npos);
    CHECK(http(port, "GET / HTTP/1.1\r\n\r\n").find("/firmware") != std::string::npos);
    std::string f = http(port, "GET /api/fw HTTP/1.1\r\n\r\n");
    CHECK(f.find("\"available\":false") != std::string::npos && f.find("\"running\":false") != std::string::npos);
    CHECK(http(port, "POST /api/fw/up HTTP/1.1\r\nContent-Length: 4\r\n\r\nabcd").find("\"ok\":false") != std::string::npos);
    const char *stf = "/tmp/test_web_fwstatus";
    piweb::Server fs;
    std::string e2;
    CHECK(fs.start(18120, {"a"}, e2));
    fs.set_fw(stf, "/tmp/gibt_es_nicht.sh", "/tmp/test_web_fwwork");
    cube::fw::Status st1; st1.phase = cube::fw::Phase::Build; st1.pct = 42; st1.text = "Bauen (3/7)";
    CHECK(cube::fw::write_status_file(stf, st1));
    f = http(18120, "GET /api/fw HTTP/1.1\r\n\r\n");
    CHECK(f.find("\"phase\":\"build\"") != std::string::npos && f.find("\"pct\":42") != std::string::npos && f.find("\"running\":true") != std::string::npos);
    CHECK(http(18120, "POST /api/fw/up HTTP/1.1\r\nContent-Length: 4\r\n\r\nabcd").find("Skript") != std::string::npos);
    unlink(stf);
    fs.stop();
  }

  // Herunterfahren/Neustart: ohne set_power nicht eingerichtet; mit Test-Programm "touch" pruefen, dass der Befehl nach der Antwort laeuft
  {
    CHECK(http(port, "POST /api/power HTTP/1.1\r\nContent-Length: 8\r\n\r\nshutdown").find("Nicht eingerichtet") != std::string::npos);
    CHECK(http(port, "GET /api/fw HTTP/1.1\r\n\r\n").find("\"power\":false") != std::string::npos);
    const char *off = "/tmp/test_web_pwr_off", *rb = "/tmp/test_web_pwr_reboot";
    unlink(off); unlink(rb);
    piweb::Server ps;
    std::string e3;
    CHECK(ps.start(18121, {"a"}, e3));
    ps.set_power("/usr/bin/touch", off, rb);
    CHECK(http(18121, "GET /api/fw HTTP/1.1\r\n\r\n").find("\"power\":true") != std::string::npos);
    CHECK(http(18121, "POST /api/power HTTP/1.1\r\nContent-Length: 4\r\n\r\nfoo\n").find("Unbekannt") != std::string::npos);
    CHECK(http(18121, "POST /api/power HTTP/1.1\r\nContent-Length: 0\r\n\r\n").find("Unbekannt") != std::string::npos);
    CHECK(http(18121, "GET /api/power HTTP/1.1\r\n\r\n").find("\"ok\":true") == std::string::npos);
    CHECK(access(off, F_OK) != 0 && access(rb, F_OK) != 0);   // bis hierhin darf nichts ausgefuehrt worden sein
    CHECK(http(18121, "POST /api/power HTTP/1.1\r\nContent-Length: 6\r\n\r\nreboot").find("\"ok\":true") != std::string::npos);
    CHECK(access(rb, F_OK) != 0);   // erst nach 2 s
    for (int i = 0; i < 40 && access(rb, F_OK) != 0; i++) usleep(100000);
    CHECK(access(rb, F_OK) == 0 && access(off, F_OK) != 0);
    CHECK(http(18121, "POST /api/power HTTP/1.1\r\nContent-Length: 9\r\n\r\nshutdown\n").find("\"ok\":true") != std::string::npos);
    for (int i = 0; i < 40 && access(off, F_OK) != 0; i++) usleep(100000);
    CHECK(access(off, F_OK) == 0);
    // laeuft gerade ein Firmware-Update, wird nicht abgeschaltet
    const char *stf2 = "/tmp/test_web_pwrfw";
    cube::fw::Status st2; st2.phase = cube::fw::Phase::Build; st2.pct = 10; st2.text = "Bauen";
    CHECK(cube::fw::write_status_file(stf2, st2));
    ps.set_fw(stf2, "/tmp/x.sh", "/tmp/test_web_fwwork");
    unlink(off);
    CHECK(http(18121, "POST /api/power HTTP/1.1\r\nContent-Length: 8\r\n\r\nshutdown").find("Update") != std::string::npos);
    sleep(3);
    CHECK(access(off, F_OK) != 0);
    unlink(stf2); unlink(rb);
    ps.stop();
  }

  // url_decode / form_get
  CHECK(piweb::url_decode("a+b%20c%C3%BC%3A") == "a b c\xC3\xBC:");
  CHECK(piweb::url_decode("%zz%4") == "%zz%4");  // kaputte Prozentfolgen bleiben stehen
  {
    std::string v;
    CHECK(piweb::form_get("act=connect&ssid=Caf%C3%A9+Net&password=pass%26wort%3D1&hidden=1", "ssid", v) && v == "Caf\xC3\xA9 Net");
    CHECK(piweb::form_get("act=connect&ssid=x&password=pass%26wort%3D1", "password", v) && v == "pass&wort=1");
    CHECK(!piweb::form_get("act=connect&ssid=x", "password", v));
    CHECK(piweb::form_get("a=1&ab=2", "ab", v) && v == "2");  // Schluessel exakt, nicht als Anfang
  }

  // WLAN-Seite: ohne Ordner nicht eingerichtet, dann mit Dateien und Auftraegen
  {
    CHECK(http(port, "GET /wlan HTTP/1.1\r\n\r\n").find("<!doctype html>") != std::string::npos);
    CHECK(http(port, "GET /api/wlan HTTP/1.1\r\n\r\n").find("\"available\":false") != std::string::npos);
    char dir[] = "/tmp/tweb_XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    const std::string d = dir;
    auto wr = [&](const char *n, const char *t) { FILE *f = fopen((d + "/" + n).c_str(), "w"); if (f) { fputs(t, f); fclose(f); } };
    wr("net_status", "hotspot Cube75 10.42.0.1\n");
    wr("wifi_list", "Home\t70\tWPA2\nCafe:Net\t55\tWPA2 WPA3\nOffen\t40\t\n");
    wr("wifi_saved", "Fritz LTE\nHome\n");
    wr("net_result", "fehler Home Passwort falsch?\n");
    piweb::Server w;
    w.set_net_dir(d);
    CHECK(w.start(18104, {"eins"}, err));
    const std::string j = http(18104, "GET /api/wlan HTTP/1.1\r\n\r\n");
    CHECK(j.find("\"available\":true") != std::string::npos && j.find("\"status\":\"hotspot\"") != std::string::npos);
    CHECK(j.find("\"ssid\":\"Cafe:Net\",\"sig\":55,\"sec\":\"WPA2 WPA3\"") != std::string::npos);
    CHECK(j.find("\"saved\":[\"Fritz LTE\",\"Home\"]") != std::string::npos && j.find("\"busy\":false") != std::string::npos);
    auto post = [&](const std::string &body) {
      return http(18104, "POST /api/wlan HTTP/1.1\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
    };
    auto slurp = [&](const char *n) { std::string t; FILE *f = fopen((d + "/" + n).c_str(), "r"); if (!f) return t; char b[512]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) t.append(b, k); fclose(f); return t; };
    CHECK(post("act=connect&ssid=Caf%C3%A9+Net&password=pass%26wort%3D1&hidden=1").find("\"ok\":true") != std::string::npos);
    CHECK(slurp("net_request") == "connect\nCaf\xC3\xA9 Net\npass&wort=1\nhidden\n");
    struct stat sb {};
    CHECK(stat((d + "/net_request").c_str(), &sb) == 0 && (sb.st_mode & 0777) == 0600);
    CHECK(http(18104, "GET /api/wlan HTTP/1.1\r\n\r\n").find("\"busy\":true") != std::string::npos);
    CHECK(post("act=scan").find("noch ein Auftrag") != std::string::npos);  // laeuft noch einer
    remove((d + "/net_request").c_str());
    CHECK(post("act=connect&ssid=X&password=abc").find("8 bis 63") != std::string::npos);
    CHECK(post("act=connect&ssid=&password=").find("\"ok\":false") != std::string::npos);
    CHECK(post("act=connect&ssid=a%0Ab&password=").find("ungueltig") != std::string::npos);
    CHECK(post("act=connect&ssid=Offen&password=").find("\"ok\":true") != std::string::npos);  // offenes Netz ohne Passwort
    CHECK(slurp("net_request") == "connect\nOffen\n\n\n");
    remove((d + "/net_request").c_str());
    CHECK(post("act=forget&name=Fritz+LTE").find("\"ok\":true") != std::string::npos && slurp("net_request") == "forget\nFritz LTE\n");
    remove((d + "/net_request").c_str());
    CHECK(post("act=scan").find("\"ok\":true") != std::string::npos && slurp("net_request") == "scan\n");
    remove((d + "/net_request").c_str());
    CHECK(post("act=quatsch").find("\"ok\":false") != std::string::npos);
    CHECK(http(18104, "POST /api/wlan HTTP/1.1\r\nContent-Length: 99999\r\n\r\nx").find("413") != std::string::npos);
    w.stop();
    int rc = system(("rm -rf " + d).c_str());
    (void)rc;
  }
  s.stop();
  CHECK(http(port, "GET / HTTP/1.1\r\n\r\n") == "CONNECT-FEHLER");
  if (g_fail) { printf("%d Fehler\n", g_fail); return 1; }
  printf("Webserver in Ordnung\n");
  return 0;
}
