// Pruefung der Protokoll-Bausteine der Home-Assistant-Schnittstelle (die Verbindung selbst prueft tools/test_ha_api.py mit aioesphomeapi).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "haapi.h"
using namespace cube::ha;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
  // varint
  for (uint64_t v : {0ull, 1ull, 127ull, 128ull, 300ull, 16384ull, 0xFFFFFFFFull, 0x123456789ABCull}) {
    std::string s; put_varint(s, v);
    size_t pos = 0; uint64_t r = 0;
    CHECK(get_varint(s, pos, r) && r == v && pos == s.size());
  }
  { std::string s = "\x80"; size_t pos = 0; uint64_t r; CHECK(!get_varint(s, pos, r)); }   // abgeschnitten
  // Rahmen: 0x00, Laenge, Typ
  { std::string f = frame(7, ""); CHECK(f.size() == 3 && f[0] == 0 && f[1] == 0 && f[2] == 7); }
  { std::string f = frame(10, std::string(200, 'x')); size_t pos = 1; uint64_t len, type; CHECK(get_varint(f, pos, len) && get_varint(f, pos, type) && len == 200 && type == 10 && f.size() == pos + 200); }
  // Felder
  { std::string o; put_str(o, 3, "Licht"); put_fixed32(o, 2, 0xA1B2C3D4u); put_bool(o, 7, true); put_float(o, 6, 0.5f); put_u32(o, 12, 3);
    std::vector<Field> f; CHECK(parse_fields(o, f) && f.size() == 5);
    CHECK(f[0].num == 3 && f[0].bytes == "Licht");
    CHECK(f[1].num == 2 && f[1].wire == 5 && f[1].v == 0xA1B2C3D4u);
    CHECK(f[2].num == 7 && f[2].v == 1);
    CHECK(f[3].num == 6 && f[3].wire == 5);
    CHECK(f[4].num == 12 && f[4].v == 3); }
  { std::string o; put_bool(o, 2, false); CHECK(o.empty()); }   // false wird nicht gesendet
  { std::vector<Field> f; CHECK(!parse_fields(std::string("\x0a\x05" "ab", 4), f)); }   // Laenge groesser als der Rest
  { std::vector<Field> f; CHECK(!parse_fields(std::string("\x0b", 1), f)); }              // unbekannter Drahttyp 3
  // WebCmd: power
  { cube::WebCmd c; CHECK(cube::parse_cmd("power=0", 10, c) && c.power == 0 && c.any()); cube::WebCmd d; d.power = 1; c.merge(d); CHECK(c.power == 1); CHECK(!cube::parse_cmd("power=2", 10, c) || c.power != 2); }
  // avahi-Datei in einen Pruefordner schreiben
  { Server sv; std::string err; Bridge b; b.state = [] { return State(); }; b.inject = [](const cube::WebCmd &) {};
    CHECK(sv.start(0, {"a"}, b, err));
    system("rm -rf /tmp/avahi_t && mkdir -p /tmp/avahi_t");
    CHECK(sv.write_avahi_service("/tmp/avahi_t"));
    CHECK(sv.write_avahi_service("/tmp/avahi_t"));   // zweites Mal: unveraendert
    FILE *f = fopen("/tmp/avahi_t/cube75-esphome.service", "r"); char buf[1024] = {0}; if (f) { fread(buf, 1, sizeof buf - 1, f); fclose(f); }
    CHECK(strstr(buf, "_esphomelib._tcp") && strstr(buf, "<name replace-wildcards=\"no\">cube75</name>") && strstr(buf, "mac="));
    CHECK(!sv.write_avahi_service("/nicht/da"));
    sv.stop(); }
  if (fails) { printf("%d Fehler\n", fails); return 1; }
  printf("Home-Assistant-Bausteine in Ordnung\n");
  return 0;
}
