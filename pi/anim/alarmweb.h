// HTTP-Schnittstelle fuer Timer, Wecker und Sanduhr, ohne Socket-Code (am PC testbar). Aenderungen gehen auch per GET.
//   GET  /api/alarm                       Status: {"timer":{...},"ring":{...},"snooze":s,"alarms":[...],"plans":[...],"blank":bool,"sand":{...}}
//   POST /api/timer/start?s=1..359999&view=sanduhr|zahl      (view auch 0|1)
//   POST /api/timer/pause | resume | stop
//   POST /api/timer/add?s=-3600..3600     Zeit zugeben oder abziehen
//   POST /api/alarm/set?i=0..7&on=0|1&h=0..23&m=0..59&days=0..127   (days: Mo=1 ... So=64, 0 = einmalig)
//   POST /api/alarm/clear?i=0..7
//   POST /api/alarm/dismiss               Klingeln beenden
//   POST /api/alarm/snooze?min=1..60      erneut klingeln lassen (Standard 5)
//   POST /api/plan/set?i=0..7&on=0|1&h=..&m=..&days=0..127&mode=off|on&bright=0..100&anim=<Name>   Zeitplan: ab dieser Zeit gilt die Regel (days 0 = jeden Tag;
//                    off = Wuerfel dunkel; on = an, bright 0 = Helligkeit unveraendert, anim leer = Animation unveraendert)
//   POST /api/plan/clear?i=0..7
//   POST /api/sand/set?mode=0..2&dur=5..5940   Aussehen (bunt/Schichten/einfarbig) und Dauer der Vorfuehrung
#pragma once
#include <string>

#include "alarm.h"
#include "liveweb.h"

namespace cube {

// true, wenn der Pfad zu /api/alarm, /api/timer oder /api/sand gehoert (Antwort in r)
bool alarm_handle_api(AlarmHub &hub, const std::string &method, const std::string &path, const std::string &query, LiveReply &r);

}  // namespace cube
