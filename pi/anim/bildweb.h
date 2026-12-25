// HTTP-Schnittstelle fuer eigene Bilder (/api/img/...), ohne Socket-Code, damit sie am PC testbar ist.
//   GET  /api/img/list                       -> {"cur":"0003","max":40,"imgs":[{"id","name","w","h","n","mode","fit","bytes"},...]}
//   POST /api/img/up?name=..&mode=0..3&fit=0|1&kind=rgb&w=..&h=..   Body: w*h*3 Bytes RGB   (Standbild, vom Handy/Browser verkleinert)
//   POST /api/img/up?name=..&mode=..&fit=..&kind=gif                Body: die GIF-Datei
//   GET|POST /api/img/show?id=0003           -> Bild zeigen (schaltet auf die Animation "bild")
//   GET|POST /api/img/set?id=0003&mode=..&fit=..&name=..   -> Modus, Anpassung, Name aendern
//   GET|POST /api/img/del?id=0003            -> loeschen
//   GET  /api/img/thumb?id=0003              -> Vorschau (BMP)
#pragma once
#include <string>

namespace cube {
namespace bild {

struct ApiReply {
  int status = 200;
  std::string ctype = "application/json; charset=utf-8";
  std::string body;
  bool show = false;  // der Webserver soll auf die Animation "bild" umschalten
};

// true, wenn der Pfad zu /api/img/ gehoert (die Antwort steht dann in r)
bool handle_api(const std::string &method, const std::string &path, const std::string &query, const std::string &body, ApiReply &r);

}  // namespace bild
}  // namespace cube
