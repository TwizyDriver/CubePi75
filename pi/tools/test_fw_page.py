# Browser-Test der Firmware-Seite (/firmware) mit einem Schein-Wuerfel: spielt im Browser (Chrome, Playwright) einen Update-Lauf ab:
# erst ein alter "fertig"-Stand vom letzten Update, dann Bauen, Verbindungsabbruch beim Neustart, Neustart, fertig.
# Die Seite muss am Ende "Fertig: Version 1.3" zeigen. Aufruf: pi_cube --dry --web --web-port 8099 starten, dann
#   python3 tools/test_fw_page.py http://localhost:8099/firmware      (Zip-Datei fuer den Upload: Pfad unten anpassen)
import time, sys, json
from playwright.sync_api import sync_playwright
URL = sys.argv[1]
t_click = [None]
def js(ph, pct, text, running, age, ver):
    return json.dumps({"ver": ver, "available": True, "phase": ph, "pct": pct, "text": text, "running": running, "age": age})
def api(route):
    u = route.request.url
    if u.endswith("/api/fw/up"):
        route.fulfill(status=200, content_type="application/json", body='{"ok":true}'); return
    if t_click[0] is None:
        route.fulfill(status=200, content_type="application/json", body=js("done", 100, "Version 1.2", False, 300, "1.2")); return
    t = time.time() - t_click[0]
    if t < 2.5:   body = js("done", 100, "Version 1.2", False, 300, "1.2")          # alter Stand vom letzten Update
    elif t < 5:   body = js("build", 40, "Bauen (10/46)", True, 1, "1.2")
    elif t < 10:  route.abort(); return                                               # Neustart: nicht erreichbar
    elif t < 14:  body = js("restart", 95, "Neustart", True, 1, "1.3")
    else:         body = js("done", 100, "Version 1.3", False, 0, "1.3")
    route.fulfill(status=200, content_type="application/json", body=body)
with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"])
    pg = b.new_page()
    pg.on("dialog", lambda d: (t_click.__setitem__(0, time.time()), d.accept()))
    pg.route("**/api/fw/up", api); pg.route("**/api/fw?*", api); pg.route("**/api/fw", api)
    pg.goto(URL)
    pg.set_input_files("#file", "/tmp/p13/good13.zip")
    pg.click("#go")
    t0 = time.time(); last = None
    while time.time() - t0 < 24:
        cur = (pg.inner_text("#msg"), pg.inner_text("#pt"), pg.inner_text("#ver"))
        if cur != last:
            print(f"{time.time()-t0:5.1f}s  {cur}", flush=True); last = cur
        time.sleep(0.4)
    b.close()
