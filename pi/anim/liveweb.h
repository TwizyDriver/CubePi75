// HTTP-Schnittstelle fuer Uhr und Wetter (/api/live...), ohne Socket-Code, damit sie am PC testbar ist.
//   GET  /api/live                    -> Einstellungen und aktuelle Wetterdaten
//   GET  /api/live/search?q=Name|PLZ  -> {"results":[{"name","label","region","country","postcode","lat","lon"},...]}  (blockiert bis zur Antwort, bis ~20 s)
//   POST /api/live/set?place=..&lat=..&lon=..   Ort setzen (alle drei zusammen), clear=1 loescht den Ort
//                    &minmax=0|1&rain=0|1&wind=0|1&tomorrow=0|1&wpage=3..30&refresh=5..120          (Wetter)
//                    &pages=1..7&cpage=3..60&fx=0|3|4|5|6|10                           (Uhr; pages: 1 Uhrzeit, 2 Datum, 4 Temperatur)
//   POST /api/live/refresh            -> Wetter sofort neu abrufen
#pragma once
#include <string>

#include "netweather.h"

namespace cube {

struct LiveReply {
  int status = 200;
  std::string ctype = "application/json; charset=utf-8";
  std::string body;
};

// true, wenn der Pfad zu /api/live gehoert (Antwort in r). Der Abruf (feed) ist austauschbar fuer Tests.
bool live_handle_api(WeatherFeed &feed, const std::string &method, const std::string &path, const std::string &query, LiveReply &r);

}  // namespace cube
