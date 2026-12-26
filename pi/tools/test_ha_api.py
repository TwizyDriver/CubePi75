#!/usr/bin/env python3
"""Prueft die Home-Assistant-Schnittstelle (ESPHome native API) eines laufenden pi_cube mit der Bibliothek aioesphomeapi
(dieselbe, die Home Assistant benutzt).  pip install aioesphomeapi
Aufruf: python3 tools/test_ha_api.py [HOST] [PORT] [WEB-PORT]   (Standard 127.0.0.1 6053 80)"""
import asyncio, json, sys, urllib.request
import aioesphomeapi as api

HOST = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 6053
WEB = int(sys.argv[3]) if len(sys.argv) > 3 else 80
fails = 0

def check(c, msg):
    global fails
    print(("ok     " if c else "FEHLER ") + msg)
    if not c: fails += 1

def web(path):
    return json.load(urllib.request.urlopen(f"http://{HOST}:{WEB}{path}", timeout=5))

async def main():
    cli = api.APIClient(HOST, PORT, None)
    await cli.connect(login=True)
    info = await cli.device_info()
    check(info.name == "cube75" and info.project_name == "cubepi75.firmware", f"Geraet {info.name} {info.project_version} {info.mac_address}")
    ents, _ = await cli.list_entities_services()
    kinds = {type(e).__name__: e for e in ents}
    names = sorted(e.name for e in ents)
    print("Entitaeten:", names)
    check(len(ents) == 8, "8 Entitaeten")
    light = next(e for e in ents if isinstance(e, api.LightInfo))
    sel = next(e for e in ents if isinstance(e, api.SelectInfo))
    sw = next(e for e in ents if isinstance(e, api.SwitchInfo))
    num = next(e for e in ents if isinstance(e, api.NumberInfo))
    ring = next(e for e in ents if isinstance(e, api.BinarySensorInfo))
    btn = {e.name: e for e in ents if isinstance(e, api.ButtonInfo)}
    check(len(sel.options) > 20 and len(set(sel.options)) == len(sel.options), f"Animationsliste {len(sel.options)} Eintraege, eindeutig")
    states = {}
    ev = asyncio.Event()
    def on_state(s):
        states[s.key] = s
        ev.set()
    cli.subscribe_states(on_state)
    async def wait(pred, t=4.0):
        end = asyncio.get_event_loop().time() + t
        while asyncio.get_event_loop().time() < end:
            if pred(): return True
            ev.clear()
            try: await asyncio.wait_for(ev.wait(), 0.5)
            except asyncio.TimeoutError: pass
        return pred()
    check(await wait(lambda: len(states) == 5), "alle 5 Zustaende kommen nach dem Abonnieren")
    # Licht
    cli.light_command(light.key, state=True, brightness=0.5)
    check(await wait(lambda: states[light.key].state and abs(states[light.key].brightness - 0.5) < 0.01), "Licht an, Helligkeit 50 %")
    check(abs(web("/api/state")["bright"] - 128) <= 1, f"Helligkeit am Wuerfel {web('/api/state')['bright']}")
    cli.light_command(light.key, state=False)
    check(await wait(lambda: not states[light.key].state), "Licht aus (Wuerfel dunkel)")
    check(web("/api/alarm")["blank"] is True, "Webseite meldet dunkel")
    cli.light_command(light.key, state=True)
    check(await wait(lambda: states[light.key].state), "Licht wieder an")
    # Animation
    target = sel.options[5]
    cli.select_command(sel.key, target)
    check(await wait(lambda: getattr(states[sel.key], "state", None) == target), f"Animation '{target}' gewaehlt")
    check(web("/api/state")["anim"] == 5, "Webseite meldet Animation 5")
    cli.button_command(btn["Weiter"].key)
    check(await wait(lambda: states[sel.key].state == sel.options[6]), "Taste Weiter -> Animation 6")
    cli.button_command(btn["Zurück"].key)
    check(await wait(lambda: states[sel.key].state == sel.options[5]), "Taste Zurueck -> Animation 5")
    # Nachtruhe
    cli.switch_command(sw.key, True)
    check(await wait(lambda: states[sw.key].state), "Nachtruhe an")
    pl = web("/api/alarm")["plans"]
    check(pl[6]["on"] and pl[6]["off"] and (pl[6]["h"], pl[6]["m"]) == (22, 0) and pl[7]["on"] and not pl[7]["off"] and (pl[7]["h"], pl[7]["m"]) == (6, 30), "Regeln 6/7 = 22:00 aus, 06:30 an")
    cli.switch_command(sw.key, False)
    check(await wait(lambda: not states[sw.key].state), "Nachtruhe aus")
    # Timer
    cli.number_command(num.key, 2)
    check(await wait(lambda: states[num.key].state == 2.0), "Timer 2 min gestartet")
    check(web("/api/alarm")["timer"]["active"], "Webseite: Timer laeuft")
    cli.number_command(num.key, 0)
    check(await wait(lambda: states[num.key].state == 0.0), "Timer gestoppt")
    # Alarm: Timer von 1 s starten (ueber die Webseite), klingeln lassen, per Taste quittieren
    web("/api/timer/start?s=1&view=sanduhr")
    check(await wait(lambda: states[ring.key].state, 6), "Alarm klingelt (Binaersensor)")
    cli.button_command(btn["Alarm quittieren"].key)
    check(await wait(lambda: not states[ring.key].state), "Alarm quittiert")
    await cli.disconnect()
    print("Fertig." if not fails else f"{fails} Fehler")
    return fails

sys.exit(1 if asyncio.run(main()) else 0)
