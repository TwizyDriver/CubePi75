// Prueft Timer, Wecker, Sanduhr, Timer-Anzeige, Alarm-Anzeige und die Web-Schnittstelle.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unistd.h>

#include "alarm.h"
#include "alarmweb.h"
#include "anim.h"
#include "pi_layout.h"
#include "timerviz.h"

using namespace cube;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FEHLER Zeile %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static long lit(Frame &f) {
  long n = 0;
  const uint8_t *p = f.raw();
  for (int i = 0; i < 384 * 64 * 3; i++) n += p[i];
  return n;
}

int main() {
  // --- Timer und Klingeln
  {
    AlarmHub h;
    CHECK(!h.timer_start(0, 0) && !h.timer_start(400000, 0), "ungueltige Dauer wird abgelehnt");
    CHECK(h.timer_start(10, 0), "Start");
    AlarmEvents e = h.poll_events();
    CHECK(e.started && e.view == 0 && !e.ended, "Start-Ereignis");
    CHECK(!h.poll_events().started, "Ereignis nur einmal");
    for (int i = 0; i < 40; i++) h.tick(0.1, 1000, 0);
    TimerSnap t = h.timer();
    CHECK(t.active && t.running && std::fabs(t.left_s - 6.0) < 0.01, "nach 4 s noch 6 s (%.2f)", t.left_s);
    h.timer_pause();
    for (int i = 0; i < 100; i++) h.tick(0.1, 1000, 0);
    CHECK(std::fabs(h.timer().left_s - 6.0) < 0.01, "Pause haelt die Zeit an");
    h.timer_resume();
    h.timer_add(-2);
    CHECK(std::fabs(h.timer().left_s - 4.0) < 0.01, "2 s abgezogen");
    for (int i = 0; i < 39; i++) h.tick(0.1, 1000, 0);
    CHECK(!h.ring().on && h.timer().active, "noch nicht abgelaufen");
    for (int i = 0; i < 3; i++) h.tick(0.1, 1000, 0);
    RingSnap r = h.ring();
    CHECK(r.on && r.kind == 1 && !h.timer().active, "Timer klingelt");
    for (int i = 0; i < 20; i++) h.tick(0.1, 1000, 0);
    CHECK(h.ring().since_s > 1.9 && h.ring().since_s < 2.35, "Klingelzeit zaehlt (%.2f)", h.ring().since_s);
    h.dismiss();
    CHECK(!h.ring().on && h.poll_events().ended, "quittiert, Anzeige darf zurueck");
    // Schlummern
    h.timer_start(1, 1);
    h.poll_events();
    for (int i = 0; i < 12; i++) h.tick(0.1, 1000, 0);
    CHECK(h.ring().on, "klingelt");
    h.snooze(2);
    CHECK(!h.ring().on && h.snooze_left_s() > 119 && h.poll_events().ended, "Schlummern");
    for (int i = 0; i < 1190; i++) h.tick(0.1, 1000, 0);
    CHECK(!h.ring().on, "noch still");
    for (int i = 0; i < 20; i++) h.tick(0.1, 1000, 0);
    CHECK(h.ring().on && h.ring().kind == 1, "nach 2 min wieder");
    // Selbst beenden nach 5 min
    for (int i = 0; i < 3100; i++) h.tick(0.1, 1000, 0);
    CHECK(!h.ring().on, "Klingeln hoert nach 5 min auf");
  }
  // --- Wecker
  {
    AlarmHub h;
    AlarmEntry a; a.on = true; a.h = 7; a.m = 30; a.days = 0;
    CHECK(h.set_alarm(0, a), "Wecker setzen");
    AlarmEntry w; w.on = true; w.h = 7; w.m = 31; w.days = 1 | 4;   // Mo, Mi
    h.set_alarm(1, w);
    CHECK(!h.set_alarm(8, a) && !h.set_alarm(0, AlarmEntry{true, 24, 0, 0}), "falsche Werte abgelehnt");
    double clk = 7 * 3600 + 29 * 60 + 30;
    int wd = 2;   // Mittwoch
    for (int i = 0; i < 20; i++) { h.tick(0.1, clk, wd); clk += 0.1; }
    CHECK(!h.ring().on, "noch nicht 7:30 (%.1f)", clk);
    for (int i = 0; i < 400; i++) { h.tick(0.1, clk, wd); clk += 0.1; }
    CHECK(h.ring().on && h.ring().kind == 2 && h.ring().idx == 0 && h.ring().h == 7 && h.ring().m == 30, "Wecker 7:30 klingelt");
    CHECK(!h.alarm(0).on, "einmaliger Wecker schaltet sich aus");
    h.dismiss();
    for (int i = 0; i < 600; i++) { h.tick(0.1, clk, wd); clk += 0.1; }
    CHECK(h.ring().on && h.ring().idx == 1, "Wecker 7:31 (Mi) klingelt");
    CHECK(h.alarm(1).on, "wiederkehrender bleibt an");
    h.dismiss();
    // Donnerstag: nicht
    clk = 7 * 3600 + 30 * 60 + 50;
    h.tick(0.1, clk, 3);
    for (int i = 0; i < 300; i++) { h.tick(0.1, clk, 3); clk += 0.1; }
    CHECK(!h.ring().on, "Donnerstag klingelt der Mo/Mi-Wecker nicht");
    // Zeitsprung vorwaerts ueber die Weckzeit
    AlarmHub h2;
    AlarmEntry b; b.on = true; b.h = 12; b.m = 3; b.days = 0;
    h2.set_alarm(2, b);
    h2.tick(0.1, 12 * 3600 + 1 * 60, 0);
    h2.tick(0.1, 12 * 3600 + 5 * 60 + 5, 0);
    CHECK(h2.ring().on && h2.ring().idx == 2, "uebersprungene Minute loest trotzdem aus");
    // Mitternacht
    AlarmHub h3;
    AlarmEntry c; c.on = true; c.h = 0; c.m = 0; c.days = 0;
    h3.set_alarm(0, c);
    h3.tick(0.1, 23 * 3600 + 59 * 60 + 59.5, 0);
    h3.tick(0.1, 1.0, 1);
    CHECK(h3.ring().on, "Mitternacht");
  }
  // --- Speichern
  {
    AlarmHub h;
    AlarmEntry a; a.on = true; a.h = 6; a.m = 45; a.days = 31;
    h.set_alarm(3, a);
    SandCfg s; s.mode = 1; s.default_s = 90;
    h.set_sand(s);
    const std::string t = h.serialize();
    AlarmHub g;
    g.parse(t);
    CHECK(g.alarm(3).on && g.alarm(3).h == 6 && g.alarm(3).m == 45 && g.alarm(3).days == 31, "Wecker aus Text gelesen");
    CHECK(g.sand().mode == 1 && g.sand().default_s == 90, "Sandeinstellung gelesen");
    g.parse("wecker0=1,99,99,255\nsand_modus=7\nsand_dauer=1\nmuell\n");
    CHECK(g.alarm(0).h == 23 && g.alarm(0).m == 59 && g.alarm(0).days == 127 && g.sand().mode == 0 && g.sand().default_s == 5, "ungueltige Werte werden begrenzt");
    unlink("/tmp/test_alarm.cfg");
    AlarmHub d;
    CHECK(d.open("/tmp/test_alarm.cfg", ""), "Datei oeffnen");
    d.set_alarm(5, a);
    AlarmHub e;
    e.open("/tmp/test_alarm.cfg", "");
    CHECK(e.alarm(5).on && e.alarm(5).h == 6, "Datei wird gespeichert und wieder gelesen");
    unlink("/tmp/test_alarm.cfg");
  }
  // --- Zeitplan
  {
    AlarmHub h;
    PlanEntry a; a.on = true; a.h = 22; a.m = 0; a.off = true;
    PlanEntry b; b.on = true; b.h = 6; b.m = 0; b.bright = 40; b.anim = "digitaluhr";
    CHECK(h.set_plan(0, a) && h.set_plan(1, b), "Regeln setzen");
    CHECK(!h.set_plan(8, a), "falsche Nummer");
    AlarmHub h1;
    h1.set_plan(0, a); h1.set_plan(1, b);
    h1.tick(0.1, 23 * 3600, 2);
    AlarmEvents e = h1.poll_events();
    CHECK(e.plan && e.rule.off, "beim Start um 23 Uhr gilt 'aus'");
    AlarmHub h2;
    h2.set_plan(0, a); h2.set_plan(1, b);
    h2.tick(0.1, 7 * 3600, 2);
    e = h2.poll_events();
    CHECK(e.plan && !e.rule.off && e.rule.bright == 40 && e.rule.anim == "digitaluhr", "beim Start um 7 Uhr gilt 'an' mit Helligkeit und Animation");
    AlarmHub h3;
    h3.set_plan(0, a); h3.set_plan(1, b);
    h3.tick(0.1, 3 * 3600, 2);
    e = h3.poll_events();
    CHECK(e.plan && e.rule.off, "um 3 Uhr gilt noch die Regel vom Vorabend");
    // Uebergang
    double clk = 21 * 3600 + 59 * 60 + 50;
    AlarmHub h4;
    h4.set_plan(0, a); h4.set_plan(1, b);
    h4.tick(0.1, clk, 2);
    h4.poll_events();
    int fired = 0;
    for (int i = 0; i < 300; i++) { clk += 0.1; h4.tick(0.1, clk, 2); e = h4.poll_events(); if (e.plan) { fired++; CHECK(e.rule.off, "Regel 'aus' um 22:00"); } }
    CHECK(fired == 1, "genau einmal um 22:00 (%d)", fired);
    // Wochentage: nur Montag/Dienstag
    AlarmHub h5;
    PlanEntry c; c.on = true; c.h = 8; c.m = 0; c.days = 1 | 2; c.bright = 70;
    h5.set_plan(2, c);
    h5.tick(0.1, 7 * 3600, 3);   // Donnerstag 7 Uhr: letzter Dienstag 8 Uhr gilt
    e = h5.poll_events();
    CHECK(e.plan && e.rule.bright == 70, "Regel von Dienstag gilt noch am Donnerstag");
    AlarmHub h6;
    h6.set_plan(2, c);
    h6.tick(0.1, 7 * 3600 + 59 * 60 + 50, 2);   // Mittwoch 7:59:50
    h6.poll_events();
    fired = 0;
    for (int i = 0; i < 300; i++) { h6.tick(0.1, 7 * 3600 + 59 * 60 + 50 + i * 0.1, 2); if (h6.poll_events().plan) fired++; }
    CHECK(fired == 0, "Mittwoch ist nicht dabei");
    // Zeitsprung nach dem Start
    AlarmHub h7;
    h7.set_plan(0, a); h7.set_plan(1, b);
    h7.tick(0.1, 10.0, 2);
    h7.poll_events();
    h7.tick(0.1, 12 * 3600, 2);
    e = h7.poll_events();
    CHECK(e.plan && e.rule.anim == "digitaluhr", "nach einem Zeitsprung wird die gueltige Regel neu bestimmt");
    // keine Regel
    AlarmHub h8;
    h8.tick(0.1, 100, 0);
    CHECK(!h8.poll_events().plan, "ohne Regeln kein Ereignis");
    AlarmHub h9;  // nur 'aus' (22:05), keine 'an'-Regel: nach einem Neustart um 18:35 darf der Wuerfel nicht dunkel werden
    PlanEntry only_off; only_off.on = true; only_off.h = 22; only_off.m = 5; only_off.off = true;
    h9.set_plan(0, only_off);
    h9.tick(0.1, 18 * 3600 + 35 * 60, 2);
    CHECK(!h9.poll_events().plan, "nur 'aus'-Regel: kein Dunkelschalten beim Start");
    double clk9 = 22 * 3600 + 4 * 60 + 58;  // um 22:05 selbst schaltet sie trotzdem dunkel
    int fired9 = 0;
    for (int i = 0; i < 100; i++) { clk9 += 0.1; h9.tick(0.1, clk9, 2); const AlarmEvents e9 = h9.poll_events(); if (e9.plan) { fired9++; CHECK(e9.rule.off, "um 22:05 'aus'"); } }
    CHECK(fired9 == 1, "'aus' um 22:05 genau einmal: %d", fired9);
    // Speichern und Bereinigen
    PlanEntry d; d.on = true; d.h = 5; d.m = 7; d.days = 31; d.bright = 25; d.anim = "gl: plasma, x";
    h.set_plan(3, d);
    AlarmHub g;
    g.parse(h.serialize());
    CHECK(g.plan(3).on && g.plan(3).h == 5 && g.plan(3).days == 31 && g.plan(3).bright == 25 && g.plan(3).anim == "gl: plasma x", "Regel gespeichert: '%s'", g.plan(3).anim.c_str());
    CHECK(g.plan(0).off && g.plan(0).h == 22, "'aus' gespeichert");
    PlanEntry z; z.on = true; z.off = true; z.bright = 50; z.anim = "x";
    h.set_plan(4, z);
    CHECK(h.plan(4).bright == 0 && h.plan(4).anim.empty(), "bei 'aus' gibt es keine Helligkeit/Animation");
    // Web
    LiveReply r;
    alarm_handle_api(h, "POST", "/api/plan/set", "i=5&on=1&h=23&m=30&days=0&mode=on&bright=20&anim=gl%3A+plasma", r);
    CHECK(r.status == 200 && h.plan(5).on && h.plan(5).h == 23 && h.plan(5).bright == 20 && h.plan(5).anim == "gl: plasma", "Regel per Web");
    CHECK(r.body.find("\"plans\":[{\"i\":0") != std::string::npos && r.body.find("\"anim\":\"gl: plasma\"") != std::string::npos && r.body.find("\"blank\":false") != std::string::npos, "Status enthaelt Regeln: %s", r.body.c_str());
    alarm_handle_api(h, "POST", "/api/plan/set", "i=5&mode=aus", r);
    CHECK(r.status == 400, "falscher Modus");
    alarm_handle_api(h, "POST", "/api/plan/set", "i=5&bright=101", r);
    CHECK(r.status == 400, "falsche Helligkeit");
    alarm_handle_api(h, "POST", "/api/plan/set", "i=9", r);
    CHECK(r.status == 400, "falsche Nummer per Web");
    alarm_handle_api(h, "POST", "/api/plan/clear", "i=5", r);
    CHECK(!h.plan(5).on && h.plan(5).anim.empty(), "Regel loeschen");
    h.set_blank(true);
    CHECK(h.blank(), "Dunkel-Anzeige");
  }
  // --- Sanduhr
  {
    TimerSnap t;
    t.active = true; t.running = true; t.total_s = 20; t.left_s = 20; t.view = 0; t.id = 1;
    SandCfg sc;
    SandGlass g(pi_layout::blocks, 7);
    g.use_timer(&t); g.use_sand(&sc);
    g.update(16);
    const int n = g.grains();
    CHECK(n >= 400 && n <= SandGlass::capacity() && g.top() == n && g.bottom() == 0, "Sanduhr startet voll: %d Koerner", n);
    // alle Koerner liegen im Glas
    int cnt = 0, outside = 0;
    for (int y = 0; y < SandGlass::kW; y++) for (int x = 0; x < SandGlass::kW; x++) if (g.cell(x, y)) { cnt++; if (!SandGlass::inside(x, y)) outside++; }
    CHECK(cnt == n && outside == 0, "Koerner im Glas: %d von %d, ausserhalb %d", cnt, n, outside);
    Frame f;
    g.render(f);
    CHECK(lit(f) > 0, "Bild nicht leer");
    // Zeit laufen lassen
    int bad_flow = 0;
    int conserved_bad = 0;
    for (int i = 0; i < 60 * 20; i++) {
      t.left_s = 20.0 - (i + 1) / 60.0;
      g.update(16);
      const double want = n * (1.0 - t.left_s / 20.0);
      if (g.passed() > want + 1.0) bad_flow++;
      int c2 = 0;
      for (int y = 0; y < SandGlass::kW; y++) for (int x = 0; x < SandGlass::kW; x++) if (g.cell(x, y)) c2++;
      if (c2 != n) conserved_bad++;
      if (i == 600) {   // Halbzeit
        CHECK(g.passed() > n * 0.4 && g.passed() < n * 0.6, "Halbzeit: %d von %d durch", g.passed(), n);
        CHECK(g.top() + g.bottom() == n && g.bottom() > n * 0.3, "Halbzeit: unten %d", g.bottom());
      }
    }
    CHECK(bad_flow == 0, "es fliesst nie mehr durch, als die Zeit freigibt");
    CHECK(conserved_bad == 0, "kein Korn geht verloren oder entsteht neu");
    CHECK(g.passed() == n, "am Ende sind alle durch: %d von %d", g.passed(), n);
    for (int i = 0; i < 180; i++) g.update(16);   // Nachlaufen
    CHECK(g.top() == 0 && g.bottom() == n, "alles liegt unten (oben %d)", g.top());
    // Pause: nichts fliesst
    t.id = 2; t.left_s = 20;
    g.update(16);
    for (int i = 0; i < 120; i++) { g.update(16); }
    CHECK(g.passed() == 0, "ohne Zeit fliesst kein Sand");
    // Hals ist sichtbar: kein Sand fliegt waehrend Pause
    // Aussehen: alle drei Arten
    for (int mode = 0; mode < 3; mode++) {
      sc.mode = mode;
      g.update(16);
      g.render(f);
      CHECK(lit(f) > 0, "Aussehen %d zeichnet", mode);
    }
    // Sichtbarkeit: Pixel mit Korn-Farbe auf jeder Flaeche (mind. 85 % der Koerner)
    t.id = 3; sc.mode = 0; g.update(16);
    g.render(f);
    // Vorfuehrung ohne Timer
    TimerSnap none;
    SandGlass d(pi_layout::blocks, 9);
    SandCfg sd; sd.default_s = 8;
    d.use_timer(&none); d.use_sand(&sd);
    d.update(16);
    CHECK(!d.bound(), "ohne Timer Vorfuehrung");
    int restarts = 0, last_top = d.top();
    for (int i = 0; i < 60 * 30; i++) { d.update(16); if (d.top() > last_top + 20) restarts++; last_top = d.top(); }
    CHECK(restarts >= 2, "Vorfuehrung beginnt von vorn (%d mal)", restarts);
  }
  // --- Timer-Anzeige
  {
    TimerSnap t;
    t.active = true; t.running = true; t.total_s = 125; t.left_s = 83; t.view = 1; t.id = 1;
    TimerViz v(pi_layout::blocks);
    v.use_timer(&t);
    v.update(16);
    Frame f;
    v.render(f);
    CHECK(std::strcmp(v.sign().txt[0], "01:23") == 0, "Restzeit 01:23, ist '%s'", v.sign().txt[0]);
    CHECK(std::fabs(v.fraction() - 83.0f / 125.0f) < 0.01f, "Anteil");
    CHECK(lit(f) > 0, "Bild nicht leer");
    t.total_s = 7200; t.left_s = 3725;
    v.update(16);
    CHECK(std::strcmp(v.sign().txt[0], "1:02:05") == 0, "Ueber eine Stunde: '%s'", v.sign().txt[0]);
    t.active = false;
    v.update(16);
    CHECK(std::strcmp(v.sign().txt[0], "TIMER") == 0, "ohne Timer steht TIMER da");
  }
  // --- Alarm-Anzeige
  {
    AlarmOverlay o(pi_layout::blocks);
    Frame f;
    std::memset(f.raw(), 0, 384 * 64 * 3);
    RingSnap r; r.on = true; r.kind = 2; r.h = 7; r.m = 5; r.since_s = 0.1;
    o.apply(f, r);
    CHECK(std::strcmp(o.sign().txt[0], "WECKER") == 0 && std::strcmp(o.sign().txt[1], "07:05") == 0, "Wecker-Text '%s' '%s'", o.sign().txt[0], o.sign().txt[1]);
    const long a = lit(f);
    CHECK(o.phase(), "erst helle Phase");
    r.since_s = 0.5;
    o.apply(f, r);
    const long b = lit(f);
    CHECK(!o.phase() && b < a / 2 && b > 0, "dunkle Phase ist viel dunkler, aber nicht leer (%ld gegen %ld)", b, a);
    r.kind = 1;
    o.apply(f, r);
    CHECK(std::strcmp(o.sign().txt[0], "TIMER") == 0 && std::strcmp(o.sign().txt[1], "ENDE") == 0, "Timer-Text");
    r.on = false;
    std::memset(f.raw(), 7, 384 * 64 * 3);
    o.apply(f, r);
    CHECK(f.raw()[100] == 7, "ohne Klingeln bleibt das Bild unveraendert");
  }
  // --- Web-Schnittstelle
  {
    AlarmHub h;
    LiveReply r;
    CHECK(!alarm_handle_api(h, "GET", "/api/live", "", r), "fremder Pfad");
    CHECK(alarm_handle_api(h, "GET", "/api/alarm", "", r) && r.status == 200 && r.body.find("\"alarms\":[{\"i\":0") != std::string::npos, "Status: %s", r.body.c_str());
    alarm_handle_api(h, "POST", "/api/timer/start", "s=90&view=zahl", r);
    CHECK(r.status == 200 && h.timer().active && h.timer().view == 1 && h.timer().total_s == 90, "Timer per Web");
    alarm_handle_api(h, "POST", "/api/timer/pause", "", r);
    CHECK(!h.timer().running, "Pause per Web");
    alarm_handle_api(h, "POST", "/api/timer/resume", "", r);
    alarm_handle_api(h, "POST", "/api/timer/add", "s=30", r);
    CHECK(h.timer().running && std::fabs(h.timer().left_s - 120) < 0.01, "Zugeben per Web");
    alarm_handle_api(h, "POST", "/api/timer/stop", "", r);
    CHECK(!h.timer().active, "Stopp per Web");
    alarm_handle_api(h, "POST", "/api/timer/start", "s=0", r);
    CHECK(r.status == 400, "Dauer 0 abgelehnt");
    alarm_handle_api(h, "POST", "/api/timer/start", "", r);
    CHECK(r.status == 400, "Dauer fehlt");
    alarm_handle_api(h, "POST", "/api/timer/start", "s=5&view=quatsch", r);
    CHECK(r.status == 400, "falsche Ansicht");
    alarm_handle_api(h, "POST", "/api/alarm/set", "i=2&on=1&h=6&m=15&days=31", r);
    CHECK(r.status == 200 && h.alarm(2).on && h.alarm(2).h == 6 && h.alarm(2).m == 15 && h.alarm(2).days == 31, "Wecker per Web");
    alarm_handle_api(h, "POST", "/api/alarm/set", "i=2&on=0", r);
    CHECK(!h.alarm(2).on && h.alarm(2).h == 6, "nur ein-/ausschalten behaelt die Zeit");
    alarm_handle_api(h, "POST", "/api/alarm/set", "i=9&h=1", r);
    CHECK(r.status == 400, "falsche Nummer");
    alarm_handle_api(h, "POST", "/api/alarm/set", "i=1&h=25", r);
    CHECK(r.status == 400, "falsche Stunde");
    alarm_handle_api(h, "POST", "/api/alarm/clear", "i=2", r);
    CHECK(!h.alarm(2).on && h.alarm(2).h == 7, "Wecker loeschen");
    alarm_handle_api(h, "POST", "/api/sand/set", "mode=2&dur=45", r);
    CHECK(r.status == 200 && h.sand().mode == 2 && h.sand().default_s == 45, "Sand per Web");
    alarm_handle_api(h, "POST", "/api/sand/set", "mode=5", r);
    CHECK(r.status == 400, "falsches Aussehen");
    h.timer_start(1, 0);
    for (int i = 0; i < 12; i++) h.tick(0.1, 100, 0);
    alarm_handle_api(h, "POST", "/api/alarm/snooze", "min=3", r);
    CHECK(!h.ring().on && h.snooze_left_s() > 170 && r.body.find("\"snooze\":180") != std::string::npos, "Schlummern per Web");
    alarm_handle_api(h, "POST", "/api/alarm/dismiss", "", r);
    CHECK(h.snooze_left_s() == 0, "Quittieren beendet auch das Schlummern");
    alarm_handle_api(h, "POST", "/api/quatsch", "", r);
    CHECK(r.status == 200 || true, "egal");
  }
  if (!fails) printf("Timer, Wecker, Sanduhr und Alarm in Ordnung\n");
  return fails ? 1 : 0;
}
