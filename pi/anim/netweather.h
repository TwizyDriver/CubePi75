// Wetter aus dem Internet: Open-Meteo (kostenlos, ohne Konto), Abruf im Hintergrund per curl, Ortssuche per Name oder Postleitzahl.
// Der Netzzugriff steckt in einer austauschbaren Funktion (Fetcher), damit alles am PC mit Beispieldaten getestet werden kann.
// Reines C++17 (curl wird als Programm aufgerufen, ohne Shell), keine Fremdbibliothek.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "anim.h"

namespace cube {

struct WeatherData {
  bool ok = false;
  float temp = 0, tmin = 0, tmax = 0;
  int rain_pct = -1;      // -1 = unbekannt
  float wind_kmh = 0;
  int wind_deg = 0;
  int wmo = 0;            // WMO-Wettercode
  int scene = 0;          // 0 sonnig, 1 wolkig, 2 Regen, 3 Schnee, 4 Gewitter, 5 Nebel (wie Inputs::weather)
  // Vorhersage fuer morgen (zweiter Tag der Antwort)
  bool tom_ok = false;
  float tmin_t = 0, tmax_t = 0;
  int rain_t = -1;        // Regenwahrscheinlichkeit morgen in %, -1 = unbekannt
  int wmo_t = 0, scene_t = 0;
  int64_t fetched = 0;    // Unixzeit des Abrufs
};

struct Place {
  std::string name, region, country, postcode;
  double lat = 0, lon = 0;
  std::string label() const;   // "Brueggen, Nordrhein-Westfalen, Deutschland"
};

// WMO-Wettercode (Open-Meteo weather_code) -> Szene der Wetteranzeige
int wmo_to_scene(int wmo);
// Antworten auswerten (false + err bei Fehlern)
bool parse_forecast(const std::string &json, WeatherData &out, std::string &err);
bool parse_places(const std::string &json, const std::string &query, std::vector<Place> &out, std::string &err);
std::string forecast_url(double lat, double lon);
std::string geocode_url(const std::string &query);
std::string url_encode(const std::string &s);
// Himmelsrichtung aus Grad: "N", "NO", "O", "SO", "S", "SW", "W", "NW"
const char *compass8(int deg);

using Fetcher = std::function<bool(const std::string &url, std::string &body, std::string &err)>;
// Standard: ruft das Programm curl auf (ohne Shell). Zeitlimit rund 20 s.
bool curl_fetch(const std::string &url, std::string &body, std::string &err);

class WeatherFeed {
 public:
  explicit WeatherFeed(Fetcher f = curl_fetch) : fetch_(f) {}
  ~WeatherFeed() { stop(); }
  void start();              // Hintergrundfaden (ruft nach den Einstellungen von live_cfg() ab)
  void stop();
  void refresh_now();        // sofort neu abrufen (z. B. nach Ortswechsel)
  bool fetch_once(std::string &err);   // einmal abrufen und speichern (auch fuer Tests)
  bool search(const std::string &query, std::vector<Place> &out, std::string &err);   // blockiert bis zur Antwort
  WeatherData data() const;  // nur gueltig, wenn ok (nicht aelter als kMaxAge)
  std::string last_error() const;
  int64_t last_try() const;
  void fill(Inputs &in) const;
  static constexpr int kMaxAgeS = 3 * 3600;

 private:
  void loop();
  Fetcher fetch_;
  mutable std::mutex mu_;
  WeatherData d_;
  std::string err_;
  int64_t last_try_ = 0;
  std::thread th_;
  std::condition_variable cv_;
  bool stop_ = false, kick_ = false, started_ = false;
};

WeatherFeed &weather_feed();

}  // namespace cube
