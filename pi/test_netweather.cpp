// Prueft Wetterabruf (mit Beispielantworten, ohne Netz), Ortssuche, JSON-Leser und die Einstellungsdatei.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

#include "livecfg.h"
#include "liveweb.h"
#include "minijson.h"
#include "netweather.h"

using namespace cube;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FEHLER Zeile %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static const char *kForecast = R"({"latitude":51.2,"longitude":6.1,"generationtime_ms":0.2,"utc_offset_seconds":3600,"timezone":"Europe/Berlin",
"current_units":{"time":"iso8601","temperature_2m":"°C"},
"current":{"time":"2026-12-26T14:15","interval":900,"temperature_2m":3.46,"weather_code":61,"wind_speed_10m":18.4,"wind_direction_10m":247},
"daily_units":{"time":"iso8601"},
"daily":{"time":["2026-12-26","2026-12-27"],"weather_code":[61,3],"temperature_2m_max":[5.2,8.9],"temperature_2m_min":[-0.8,2.1],"precipitation_probability_max":[72,15]}})";

static const char *kPlaces = R"({"results":[
{"id":2951,"name":"Br\u00fcggen","latitude":51.2397,"longitude":6.1869,"elevation":50.0,"feature_code":"PPL","country_code":"DE","timezone":"Europe/Berlin","postcodes":["41379"],"country":"Deutschland","admin1":"Nordrhein-Westfalen","admin2":"D\u00fcsseldorf"},
{"id":1,"name":"Bruggen","latitude":50.1,"longitude":4.2,"country":"Belgien"},
{"id":2,"name":"ohne Koordinaten"}],"generationtime_ms":0.5})";

int main() {
  // JSON-Leser
  {
    mj::Value v;
    CHECK(mj::parse(R"({"a":[1,2.5,-3e2],"b":{"c":"x\ny\u00e4\ud83d\ude00"},"d":null,"e":true})", v), "parse");
    CHECK(v.path("a") && v.path("a")->arr.size() == 3 && v.path("a")->arr[2].num == -300.0, "Zahlen");
    CHECK(v.path("b.c") && v.path("b.c")->str == "x\ny\xC3\xA4\xF0\x9F\x98\x80", "Text mit Escape und UTF-8");
    CHECK(v.get("e") && v.get("e")->b, "bool");
    CHECK(!mj::parse("{\"a\":", v), "abgebrochen muss scheitern");
    CHECK(!mj::parse("{\"a\":nan}", v), "nan nicht erlaubt");
    CHECK(!mj::parse("[1,2,]", v), "Komma am Ende");
    CHECK(!mj::parse("{} x", v), "Rest nach dem Ende");
    std::string deep(100, '[');
    CHECK(!mj::parse(deep, v), "zu tief");
  }
  // Codes, Richtungen, URL
  CHECK(wmo_to_scene(0) == 0 && wmo_to_scene(3) == 1 && wmo_to_scene(45) == 5 && wmo_to_scene(61) == 2 && wmo_to_scene(63) == 2 && wmo_to_scene(80) == 2 &&
        wmo_to_scene(71) == 3 && wmo_to_scene(86) == 3 && wmo_to_scene(95) == 4 && wmo_to_scene(99) == 4 && wmo_to_scene(1234) == 1, "WMO-Zuordnung");
  CHECK(std::string(compass8(0)) == "N" && std::string(compass8(44)) == "NO" && std::string(compass8(90)) == "O" && std::string(compass8(247)) == "SW" &&
        std::string(compass8(359)) == "N" && std::string(compass8(-90)) == "W" && std::string(compass8(337)) == "NW", "Himmelsrichtung");
  CHECK(url_encode("Br\xC3\xBCggen 41379") == "Br%C3%BCggen%2041379", "URL-Kodierung: %s", url_encode("Br\xC3\xBCggen 41379").c_str());
  CHECK(url_encode("a&b=c?d") == "a%26b%3Dc%3Fd", "Sonderzeichen");
  {
    const std::string u = forecast_url(51.2397, 6.1869);
    CHECK(u.find("latitude=51.2397") != std::string::npos && u.find("longitude=6.1869") != std::string::npos && u.find("timezone=auto") != std::string::npos &&
          u.find("precipitation_probability_max") != std::string::npos && u.find("forecast_days=2") != std::string::npos && u.find("weather_code") != std::string::npos && u.find("https://api.open-meteo.com/v1/forecast?") == 0, "Vorhersage-URL: %s", u.c_str());
  }
  // Vorhersage auswerten
  {
    WeatherData d;
    std::string err;
    CHECK(parse_forecast(kForecast, d, err), "Vorhersage: %s", err.c_str());
    CHECK(d.tom_ok && d.scene_t == 1 && d.wmo_t == 3 && std::fabs(d.tmax_t - 8.9f) < 0.01f && std::fabs(d.tmin_t - 2.1f) < 0.01f && d.rain_t == 15, "Morgen: ok %d scene %d max %.1f min %.1f rain %d", d.tom_ok, d.scene_t, d.tmax_t, d.tmin_t, d.rain_t);
    {
      WeatherData e;
      CHECK(parse_forecast(R"({"current":{"temperature_2m":10,"weather_code":0},"daily":{"weather_code":[0],"temperature_2m_max":[12],"temperature_2m_min":[4]}})", e, err) && !e.tom_ok, "ein Tag: kein Morgen");
      CHECK(parse_forecast(R"({"current":{"temperature_2m":10,"weather_code":0},"daily":{"weather_code":[0,95],"temperature_2m_max":[12,9],"temperature_2m_min":[4,3],"precipitation_probability_max":[10,null]}})", e, err) && e.tom_ok && e.scene_t == 4 && e.rain_t == -1, "Morgen ohne Regenwert");
    }
    CHECK(d.ok && std::abs(d.temp - 3.46f) < 1e-3 && d.wmo == 61 && d.scene == 2 && std::abs(d.wind_kmh - 18.4f) < 1e-3 && d.wind_deg == 247 &&
          d.rain_pct == 72 && std::abs(d.tmax - 5.2f) < 1e-3 && std::abs(d.tmin + 0.8f) < 1e-3, "Werte");
    CHECK(!parse_forecast("{\"error\":true,\"reason\":\"Latitude must be in range\"}", d, err) && err == "Latitude must be in range", "API-Fehler: %s", err.c_str());
    CHECK(!parse_forecast("{\"current\":{}}", d, err), "ohne Werte");
    CHECK(!parse_forecast("<html>502</html>", d, err), "kein JSON");
    // ohne Tageswerte: Min/Max = aktuelle Temperatur, Regen unbekannt
    CHECK(parse_forecast(R"({"current":{"temperature_2m":10,"weather_code":0}})", d, err) && d.tmin == 10 && d.tmax == 10 && d.rain_pct == -1 && d.wind_kmh == 0, "Teildaten");
    CHECK(parse_forecast(R"({"current":{"temperature_2m":10,"weather_code":0},"daily":{"precipitation_probability_max":[null]}})", d, err) && d.rain_pct == -1, "null-Regen");
  }
  // Ortssuche auswerten
  {
    std::vector<Place> pl;
    std::string err;
    CHECK(parse_places(kPlaces, "Bruggen", pl, err), "Orte: %s", err.c_str());
    CHECK(pl.size() == 2, "zwei gueltige Orte, ist %d", (int)pl.size());
    CHECK(pl[0].name == "Br\xC3\xBCggen" && pl[0].postcode == "41379" && std::abs(pl[0].lat - 51.2397) < 1e-6 && std::abs(pl[0].lon - 6.1869) < 1e-6, "erster Ort");
    CHECK(pl[0].label() == "Br\xC3\xBCggen, Nordrhein-Westfalen, Deutschland", "Beschriftung: %s", pl[0].label().c_str());
    CHECK(pl[1].label() == "Bruggen, Belgien", "Beschriftung ohne Region: %s", pl[1].label().c_str());
    CHECK(parse_places("{\"generationtime_ms\":0.1}", "xyz", pl, err) && pl.empty(), "nichts gefunden ist kein Fehler");
    CHECK(!parse_places("{\"error\":true,\"reason\":\"kaputt\"}", "x", pl, err) && err == "kaputt", "Fehler");
  }
  // Einstellungen: Grenzen, Speichern, Laden
  {
    LiveCfg c;
    c.parse("");
    CHECK(!c.weather().has_place && c.clock().pages == (ClockCfg::kTime | ClockCfg::kDate) && c.clock().fx == 3, "Standardwerte");
    WeatherCfg w;
    w.has_place = true; w.place = "Br\xC3\xBCggen\nZeile2=x"; w.lat = 51.24; w.lon = 6.19; w.page_s = 1; w.refresh_min = 1000; w.rain = false;
    c.set_weather(w);
    const WeatherCfg r = c.weather();
    CHECK(r.has_place && r.place == "Br\xC3\xBCggen Zeile2=x" && r.page_s == 3 && r.refresh_min == 120 && !r.rain && r.wind && r.minmax, "Grenzen/Zeilenumbruch: '%s' %d %d", r.place.c_str(), r.page_s, r.refresh_min);
    w.lat = 120; c.set_weather(w);
    CHECK(!c.weather().has_place, "ungueltige Breite loescht den Ort");
    ClockCfg k;
    k.pages = 0; k.page_s = 500; k.fx = 7;
    c.set_clock(k);
    CHECK(c.clock().pages == ClockCfg::kTime && c.clock().page_s == 60 && c.clock().fx == 3, "Uhr-Grenzen: %d %d %d", c.clock().pages, c.clock().page_s, c.clock().fx);
    k.pages = 7; k.page_s = 4; k.fx = 10; c.set_clock(k);
    // Datei
    char tmpl[] = "/tmp/lcfgXXXXXX";
    const int fd = mkstemp(tmpl);
    close(fd);
    {
      LiveCfg a;
      CHECK(a.open(tmpl), "Datei oeffnen");
      WeatherCfg w2;
      w2.has_place = true; w2.place = "Freiburg, Baden-W\xC3\xBCrttemberg, Deutschland"; w2.lat = 47.99; w2.lon = 7.85; w2.wind = false; w2.page_s = 9;
      a.set_weather(w2);
      ClockCfg k2; k2.pages = 5; k2.page_s = 12; k2.fx = 6;
      a.set_clock(k2);
    }
    LiveCfg b;
    CHECK(b.open(tmpl), "Datei wieder oeffnen");
    const WeatherCfg rb = b.weather();
    CHECK(rb.has_place && rb.place == "Freiburg, Baden-W\xC3\xBCrttemberg, Deutschland" && std::abs(rb.lat - 47.99) < 1e-4 && std::abs(rb.lon - 7.85) < 1e-4 && !rb.wind && rb.page_s == 9, "Wetter aus Datei");
    CHECK(b.clock().pages == 5 && b.clock().page_s == 12 && b.clock().fx == 6, "Uhr aus Datei");
    // kuerzerer Inhalt darf keinen Rest hinterlassen
    { WeatherCfg w3 = b.weather(); w3.has_place = false; w3.place = ""; b.set_weather(w3); }
    LiveCfg c3;
    c3.open(tmpl);
    CHECK(!c3.weather().has_place && c3.clock().pages == 5, "nach dem Loeschen des Ortes");
    unlink(tmpl);
  }
  // Abruf mit Beispielantworten
  {
    live_cfg().parse("");
    std::string lastu;
    int calls = 0;
    bool fail = false;
    WeatherFeed f([&](const std::string &u, std::string &body, std::string &err) {
      lastu = u; calls++;
      if (fail) { err = "Netz weg"; return false; }
      body = u.find("geocoding") != std::string::npos ? kPlaces : kForecast;
      return true;
    });
    std::string err;
    CHECK(!f.fetch_once(err) && err == "Kein Ort eingestellt" && calls == 0, "ohne Ort kein Abruf");
    WeatherCfg w;
    w.has_place = true; w.place = "Br\xC3\xBCggen"; w.lat = 51.2397; w.lon = 6.1869;
    live_cfg().set_weather(w);
    CHECK(f.fetch_once(err), "Abruf: %s", err.c_str());
    CHECK(lastu.find("latitude=51.2397") != std::string::npos, "URL mit Ort");
    Inputs in;
    f.fill(in);
    CHECK(in.weather_ok && in.weather_place && in.weather == 2 && std::abs(in.temp_out - 3.46f) < 1e-3 && in.rain_pct == 72 && in.wind_deg == 247, "Eingaben gefuellt");
    fail = true;
    CHECK(!f.fetch_once(err) && err == "Netz weg" && f.last_error() == "Netz weg", "Fehler gemerkt");
    Inputs in2;
    f.fill(in2);
    CHECK(in2.weather_ok, "alte Werte bleiben nach einem Fehler noch gueltig");
    std::vector<Place> pl;
    fail = false;
    CHECK(f.search("Br\xC3\xBCggen", pl, err) && pl.size() == 2 && lastu.find("name=Br%C3%BCggen") != std::string::npos, "Suche");
    CHECK(!f.search("a", pl, err), "zu kurz");
    fail = true;
    CHECK(!f.search("Berlin", pl, err) && err == "Netz weg", "Suche ohne Netz");
    // Hintergrundfaden: ruft ohne Aufforderung ab und holt nach Ortswechsel neu
    fail = false;
    calls = 0;
    f.start();
    f.refresh_now();
    for (int i = 0; i < 100 && calls == 0; i++) usleep(50000);
    CHECK(calls >= 1, "Faden ruft ab");
    const int c1 = calls;
    WeatherCfg w2 = w; w2.lat = 47.99; w2.lon = 7.85; w2.place = "Freiburg";
    live_cfg().set_weather(w2);
    for (int i = 0; i < 100 && calls == c1; i++) usleep(50000);
    CHECK(calls > c1 && lastu.find("latitude=47.9900") != std::string::npos, "Ortswechsel loest Abruf aus");
    const int c2 = calls;
    ClockCfg k; k.pages = 7; live_cfg().set_clock(k);   // andere Einstellung: kein neuer Abruf
    usleep(2600000);
    CHECK(calls == c2, "Uhr-Einstellung loest keinen Abruf aus (%d -> %d)", c2, calls);
    f.stop();
  }
  // Web-Schnittstelle /api/live
  {
    live_cfg().open("/tmp/test_liveweb.cfg", "");
    live_cfg().set_weather(WeatherCfg());
    live_cfg().set_clock(ClockCfg());
    int calls = 0;
    WeatherFeed f([&](const std::string &u, std::string &body, std::string &) {
      calls++;
      body = u.find("geocoding") != std::string::npos ? kPlaces : kForecast;
      return true;
    });
    LiveReply r;
    CHECK(live_handle_api(f, "GET", "/api/live", "", r) && r.status == 200, "GET /api/live");
    CHECK(r.body.find("\"has_place\":false") != std::string::npos && r.body.find("\"ok\":false") != std::string::npos, "ohne Ort: %s", r.body.c_str());
    CHECK(!live_handle_api(f, "GET", "/api/img/x", "", r), "fremder Pfad wird nicht beansprucht");
    live_handle_api(f, "GET", "/api/live/search", "q=Br%C3%BCggen", r);
    CHECK(r.status == 200 && r.body.find("\"lat\":51.2397") != std::string::npos && r.body.find("41379") != std::string::npos, "Suche: %s", r.body.c_str());
    CHECK(r.body.find("ohne Koordinaten") == std::string::npos, "Eintrag ohne Koordinaten verworfen");
    live_handle_api(f, "GET", "/api/live/search", "q=B", r);
    CHECK(r.status == 400 && r.body.find("error") != std::string::npos, "zu kurze Suche: %s", r.body.c_str());
    live_handle_api(f, "POST", "/api/live/set", "place=Br%C3%BCggen+(41379)&lat=51.2397&lon=6.1869&minmax=1&rain=0&wind=1&wpage=7&refresh=30&pages=5&cpage=12&fx=4", r);
    CHECK(r.status == 200, "set: %s", r.body.c_str());
    const WeatherCfg w = live_cfg().weather();
    const ClockCfg c = live_cfg().clock();
    CHECK(w.has_place && w.place == "Br\xC3\xBCggen (41379)" && w.lat > 51.23 && w.rain == false && w.wind && w.page_s == 7 && w.refresh_min == 30, "Wetter-Einstellung uebernommen");
    CHECK(c.pages == 5 && c.page_s == 12 && c.fx == 4, "Uhr-Einstellung uebernommen");
    CHECK(w.tomorrow, "Morgen-Seite standardmaessig an");
    live_handle_api(f, "POST", "/api/live/set", "tomorrow=0", r);
    CHECK(r.status == 200 && !live_cfg().weather().tomorrow && r.body.find("\"tomorrow\":0") != std::string::npos && live_cfg().serialize().find("wetter_morgen=0") != std::string::npos, "Morgen-Seite abschalten: %s", r.body.c_str());
    live_handle_api(f, "POST", "/api/live/set", "tomorrow=1", r);
    live_handle_api(f, "POST", "/api/live/set", "fx=7", r);
    CHECK(r.status == 400, "unbekannter Effekt abgelehnt");
    live_handle_api(f, "POST", "/api/live/set", "place=X&lat=95&lon=1", r);
    CHECK(r.status == 400 && live_cfg().weather().lat < 90, "Breite ausserhalb abgelehnt");
    live_handle_api(f, "POST", "/api/live/set", "wpage=500&cpage=1", r);
    CHECK(live_cfg().weather().page_s == 30 && live_cfg().clock().page_s == 3, "Grenzen werden begrenzt");
    { std::string e2; CHECK(f.fetch_once(e2), "Abruf: %s", e2.c_str()); }
    live_handle_api(f, "GET", "/api/live", "", r);
    CHECK(r.body.find("\"ok\":true") != std::string::npos && r.body.find("\"wind_dir\":\"SW\"") != std::string::npos && r.body.find("\"rain_pct\":72") != std::string::npos, "Status mit Daten: %s", r.body.c_str());
    live_handle_api(f, "POST", "/api/live/set", "clear=1", r);
    CHECK(!live_cfg().weather().has_place, "Ort loeschen");
    live_handle_api(f, "GET", "/api/live/nix", "", r);
    CHECK(r.status == 404, "unbekannt -> 404");
    unlink("/tmp/test_liveweb.cfg");
  }
  // curl: nicht erreichbarer Port liefert eine Fehlermeldung statt zu haengen
  {
    std::string body, err;
    const bool ok = curl_fetch("http://127.0.0.1:9/x", body, err);
    CHECK(!ok && !err.empty(), "curl-Fehler erwartet, err='%s'", err.c_str());
    printf("curl-Fehlerfall: '%s'\n", err.c_str());
  }
  if (fails) { printf("%d Fehler\n", fails); return 1; }
  printf("Wetter-Abruf und Einstellungen in Ordnung\n");
  return 0;
}
