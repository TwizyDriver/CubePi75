# Raspberry-Pi-Test: Wuerfel-Animationen auf HUB75 (hzeller/rpi-rgb-led-matrix)

Ziel: pruefen, ob ein Raspberry Pi 3B die Panels mit hoeherer Bildwiederholrate und Farbtiefe treiben kann als der ESP32-S3, und ob
dein Animationscode unveraendert darauf laeuft. Der Ordner `anim/` ist eine Kopie aus der ESP-Firmware (ohne die reinen ESP-Dateien).

**Stand:** Das Programm ist auf dem Server gegen die echte Bibliothek uebersetzt und gelinkt, die Abbildung Bild -> Leinwand ist
am PC getestet (`make test`). Auf einem echten Pi mit Panel wurde **nichts** getestet. Pinbelegung und Optionen stammen aus dem
Quelltext der Bibliothek, die Pinnummern des HUB75-Steckers solltest du gegen dein Panel pruefen (siehe PINS.md).

**Schneller Weg: fertiges Image.** Statt der Handinstallation (Abschnitte 1 und 2 und den Dienst-Skripten) gibt es ein fertiges SD-Karten-Image mit allem drin, siehe [../image/README.md](../image/README.md). Die folgende Handinstallation ist fuer eigene Aenderungen oder ein vorhandenes System.

## 1. Pi vorbereiten (Raspberry Pi OS Lite, ohne Desktop)

```
sudo apt update && sudo apt install -y git build-essential
echo "blacklist snd_bcm2835" | sudo tee /etc/modprobe.d/blacklist-rgb-matrix.conf
sudo update-initramfs -u
```
- In `/boot/firmware/config.txt` (aeltere Systeme: `/boot/config.txt`): `dtparam=audio=off` (Bibliothek bricht sonst ab) und
  **kein** `dtoverlay=disable-bt` setzen, sonst hat der Pi keinen Bluetooth-Adapter und kein Controller (Abschnitt 7g) laesst sich koppeln (aeltere Anleitungen empfahlen es; mit `isolcpus` fuer Kern 3 war am Wuerfel kein Flackern zu sehen). Steht die Zeile schon drin: auskommentieren, ggf. `sudo apt install pi-bluetooth`, Neustart.
- In `/boot/firmware/cmdline.txt` (eine einzige Zeile!) am Ende ` isolcpus=3` anhaengen: Kern 3 gehoert dann der Anzeige.
- `sudo raspi-config` -> Schnittstellen -> Seriell: Login-Shell **Nein** (GPIO 15 ist die E-Leitung), SPI aus. Neustart.
- Netzteil: 5 V, mindestens 2,5 A fuer den Pi. `dmesg | grep -i volt` darf keine Unterspannung melden.

## 2. Bauen

```
git clone https://github.com/hzeller/rpi-rgb-led-matrix ~/rpi-rgb-led-matrix
make -C ~/rpi-rgb-led-matrix/lib -j4
cd ~/cubepi75/pi && make -j4        # einige Minuten auf dem Pi 3B
make test                      # Abbildungstest, muss "in Ordnung" melden
```

## 3. Ohne Panel: Rechenzeit der Animationen auf dem Pi messen

```
./pi_cube --bench --anim all
```
Zeigt je Animation die mittlere Rechenzeit fuer update, render und Kopieren in Millisekunden. Fuer 60 Bilder/s darf die Summe unter 16 ms
bleiben, besser deutlich darunter. Bitte schick mir diese Tabelle.

## 3b. Sechs Panels in einer Kette (`--six-1x6`, nur zum Aufbauen)
Fuer den Zusammenbau des Wuerfels, solange nur ein Port (z. B. die Handplatine) vorhanden ist: alle 6 Panels hintereinander an einen Port, das erste Panel der Kette ist Block 0 (Buchstabe A im Kalibrierbild), das zweite Block 1 usw.
```
sudo ./pi_cube --six-1x6 --anim kalibrierbild --led-slowdown-gpio=2 --led-no-drop-privs --led-brightness=60
```
Die Leinwand ist 384x64, die Auffrischrate wegen der dreifach laengeren Kette nur ca. 30 Hz (Flimmern ist hier normal, `--pace` nicht verwenden). Zum Ausrichten reicht das: Welcher Buchstabe liegt auf welcher Wuerfelflaeche, welche Ecke ist oben (`pi_layout.h`).

## 4. Ein Panel (Panel A) anschliessen und starten

Verdrahtung: PINS.md. Dann:
```
sudo ./pi_cube --led-slowdown-gpio=2 --led-show-refresh
```
Alle 5 Sekunden steht eine Zeile mit Bildrate und Rechenzeiten im Terminal, `--led-show-refresh` zeigt zusaetzlich die Wiederholrate
des Panels. Weitere Aufrufe:
```
sudo ./pi_cube --anim zauberwuerfel
sudo ./pi_cube --anim all --seconds 15
sudo ./pi_cube --panel 3                  # anderen Block des Bildes auf dem einen Panel zeigen
sudo ./pi_cube --led-brightness=100       # Standard hier 50 (Panel kann bei Vollweiss ueber 3 A ziehen)
```

### Wenn das Bild nicht stimmt
- schwarz: Sound/Bluetooth/Seriell wie oben abgeschaltet? Verdrahtung, Masse, 5 V? (`--led-panel-type=FM6126A` ist schon Standard.)
- zufaellige Pixel, Farbsaeume, Rauschen: `--led-slowdown-gpio=` auf 1, 2, 3 probieren, Kabel kuerzen, Panel mit AHCT-Puffern (A) nehmen.
- Zeilen vertauscht oder halbes Bild: E-Leitung (GPIO 15 -> Pin 8) pruefen; `--led-row-addr-type=` und `--led-multiplexing=` laut Bibliothek.
- Farben vertauscht: `--led-rgb-sequence=RBG` o. ae.
- Flimmern: `isolcpus=3` gesetzt? `--led-limit-refresh=120` stabilisiert die Rate, `--led-pwm-bits=` (Standard 11) senken erhoeht sie.
  Weitere Stellschrauben: `--led-pwm-lsb-nanoseconds`, `--led-pwm-dither-bits`.

## 5. Sechs Panels (erst nach dem Ein-Panel-Test)

Fuer das Adafruit Triple Bonnet (drei HUB75-Ausgaenge, Pegelwandler an Bord, Pinbelegung "regular"):

    sudo ./pi_cube --six --led-slowdown-gpio=2 --led-show-refresh

`--six` = 3 parallele Ketten zu je 2 Panels (Leinwand 128x192): Block 0,1 an Port 1, Block 2,3 an Port 2, Block 4,5 an Port 3. Innerhalb einer Kette
ist der niedrigere Block das Panel, das dem Pi am naechsten liegt (am Aufbau gemessen am 23.12.: die Bibliothek legt den linken Leinwandteil auf das entfernteste Panel, `pi_map.h` dreht die Reihenfolge deshalb um). `--six-2x3` ist die Alternative mit 2 Ketten zu je 3 Panels (192x128).
Die Zuordnung Block -> Leinwand ist am PC getestet (`make test`), die Hardware nicht.

Reihenfolge bei der Inbetriebnahme: (1) ein Panel an Port 1 (`sudo ./pi_cube`), (2) `sudo ./pi_cube --anim kalibrierbild --six` mit allen sechs: jedes Panel
zeigt einen Buchstaben A..F = Blocknummer 0..5 (Farbe rot bis violett) und vier Eckmarken in Cyan. So siehst du, ob die Panels in der erwarteten Kettenreihenfolge
haengen. (3) `pi_layout.h` anpassen: Panelbuchstaben stehen fuer die Blocknummer, `up_corner` je Panel ist die Zahl der Cyan-Punkte an der Ecke, die auf dem Wuerfel oben
liegt, minus 1 (wie beim ESP-Kalibrierbild). Die Werte in `pi_layout.h` stammen vom ESP-Aufbau und stimmen auf dem Pi nur, wenn die Reihenfolge der Panels gleich bleibt.
Die Schalterstellung fuer die E-Adresse am Bonnet (4. oder 8. Pad) probierst du, falls das Bild nur die halbe Hoehe zeigt oder verdreht ist.


**Standard-Einstellungen mit dem Triple Bonnet (23.12.2026, gemessen mit allen 6 Panels):** `--six --gl --pace --led-slowdown-gpio=2 --led-pwm-lsb-nanoseconds=160 --led-limit-refresh=75 --led-brightness=100`. Das Bild ist ruhig, Auffrischrate 75 Hz, Plasma zieht etwa 4,6 A (Vollweiss deutlich mehr: Netzteil pruefen). `--led-slowdown-gpio=2` ist der Standard, bei der Handverdrahtung war der beste Wert 4. `--copy-threads` bleibt bei 1 (mehr Threads lassen die Panels unregelmaessig flimmern).

## 6. OpenGL-Weg (optional, `--gl`)
Statt der CPU-Animationen rechnet ein Fragment-Shader jeden Pixel aus seiner **3D-Position auf dem Wuerfel** (Ecke = Mittelpunkt der Diagonalen, Kante 2). Die Shader
sehen dadurch ueber alle drei Flaechen zusammenhaengend aus (Plasma, Nebel, Tiefenflug in Wolken). Das Bild wird 384x64 gross in eine Textur gezeichnet
(6 Zeichnungen, eine je Panel-Block), mit `glReadPixels` zurueckgelesen und wie jede andere Animation auf die Panels kopiert.
```
sudo apt install -y libegl-dev libgles-dev     # einmalig, danach make neu
make -j4                                       # GL=1 ist Standard, make GL=0 baut ohne OpenGL
./gl_test --check                              # Geometrie: Shader-Position gegen CPU-Rechnung, muss "in Ordnung" melden
./gl_test --bench --frames 200                 # Zeichnen/Lesen je Shader in ms, ohne Panels
sudo ./pi_cube --gl --bench --six              # wie oben plus Kopieren auf die Leinwand
sudo ./pi_cube --gl --shader plasma --six --led-slowdown-gpio=2 --led-show-refresh
sudo ./pi_cube --gl --shader all --seconds 20 --six    # alle Shader nacheinander
```
- Die Statuszeile zeigt dann `GL zeichnen` und `GL lesen` in ms. Fuer 60 Bilder/s muss die Summe deutlich unter ca. 12 ms bleiben (Kern 3 gehoert der Anzeige,
  GL laeuft auf den anderen Kernen).
- EGL laeuft ohne Fenster (surfaceless, Fallback auf 1x1-Pbuffer). Das Programm startet OpenGL **vor** der Matrix, weil die Bibliothek danach Root-Rechte abgibt.
  Bricht der GL-Start mit "kein EGL-Display" ab: `ls /dev/dri` pruefen, mit `sudo` starten, bei Pi 3B+ in `/boot/firmware/config.txt` `dtoverlay=vc4-kms-v3d` (nicht `fkms`).
- Shader stehen als Text in `gl_cube.cpp` (`shade(vec3 P)` je Shader). Ein neuer Shader ist eine Funktion plus ein Eintrag in der Liste. `P` laeuft je Achse von -1 bis 1.
- Shader: `plasma`, `nebel` (fliesst mit der Schwerkraft), `feuer` (Flammen steigen auf), `tunnel` (Ringe und Streifen von der oberen/unteren Ecke), `wellen` (drei Quellen, Ringe laufen ueber die Kanten),
  `lava` (Metaball-Blasen steigen und sinken), `tiefe` (schwer), `position` (Testbild). Ohne IMU gilt als Schwerkraft die Richtung der Hochachse (Wuerfel steht auf der Ecke, (1,1,1) oben);
  Schuetteln (`uShake`) wirkt bei den meisten leicht mit.
- Weitere Shader (alle als Gegenstueck zur gleichnamigen CPU-Animation, die CPU-Version bleibt unveraendert): `seifenblase`, `marmor`, `kaleidoskop`, `moire`, `chladni`, `buntglas`, `galaxie`,
  `tesserakt`, `sterne`, `matrix` (Zeichen), `plasmasturm` (wenige dicke, seidig gefaltete Leuchtbaender mit Regenbogenverlauf auf schwarzem Wuerfel; Schuetteln = Sturm), `sternhaufen` (auf jeder Flaeche dasselbe vierfach gespiegelte Muster: Regenbogenkreuz in der Mitte, wirbelnde Schlieren in den Quadranten, Funkelpunkte; beide Looks nach Lucent-Cube-Fotos selbst nachgebaut, auf dem Pi 3B nicht gemessen), `kern` (Metallbloecke mit gluehenden Fugen, Hitzewellen, fallende Funken; Schwerkraft/IMU bestimmt Licht und Fallrichtung). Sie rechnen mit echten 64x64 Pixeln je Flaeche statt 32x32 hochgerechnet. `plasmasturm` und `sternhaufen` reagieren auf Musik (`--audio-udp`): Lautstaerke/Bass heller und mehr Verzerrung, Hoehen mehr Glanz bzw. Funkelpunkte, Schlag = Blitz, Tempo steigt mit der Lautstaerke (Uniforms `uAud`, `uBeat`, `uAT` in `gl_cube.cpp`; auch andere Shader koennen sie nutzen). Vorschau am PC:
  `./gl_test --view bild.ppm NAME SEKUNDE` (Draufsicht auf die oberen Flaechen).
- Gemeinsame Bausteine: Farbverlaeufe der CPU-Animationen als Textur (Einheit 4, 8 Paletten, `palMix()` blendet alle ca. 45 s ueber 5 s um), `uP[24]` = Werte, die der Rechner je Bild
  ausrechnet (Buntglas: 12 Scheibenmitten; Tesserakt: 16 gedrehte Ecken; Sterne: 16 grosse Sterne und 3 Sternschnuppen).
- Nicht als Shader umgesetzt (brauchen Spuren oder Zustand, ein Shader kennt nur Zeit und Schwerkraft): `schnee` (Schneehaube sammelt sich), `lichterkette`, `spirograph`, `attraktor`
  (Leuchtspuren, die ueber Sekunden verblassen). Sie laufen weiter als CPU-Animation.
- `tiefe` ist absichtlich schwer (14x12 Schleifendurchlaeufe je Pixel) und zeigt, wo die Grenze der Pi-GPU liegt; `position` ist der Testschirm (Farbe = 0,5+0,5*P).
- Auf der PC-Software-Grafik (llvmpipe) lag die Zeit bei 0,3 (plasma), 0,6 (nebel) und 3,3 ms (tiefe) je Bild. **Das sagt nichts ueber den Pi 3B+** (VideoCore IV, nur GLES2,
  keine Gleitkomma-Genauigkeit wie am PC), erst die Messung auf dem Pi zaehlt.

## 7. Handy-Bedienung und Autostart

**Gleichmäßige Helligkeit (`--pace`, hzeller-Patch):** Das Helligkeitsflackern der Pi-Ausgabe (der ESP32 hat es nicht, dort macht DMA das Timing) ließ sich mit einem kleinen Patch an der hzeller-Bibliothek beseitigen: Das Refresh-Limit wartet nicht mehr einmal am Bildende, sondern gibt jeder der 32 Zeilen einen festen Zeitslot. Einmalig einspielen und neu bauen:

```
cd ~/rpi-rgb-led-matrix && git checkout -- lib/framebuffer.cc lib/framebuffer-internal.h lib/led-matrix.cc && rm -f lib/row-pacing.h   # nur, falls schon die erste Patch-Fassung (Umgebungsvariable) eingespielt war
git apply ~/cubepi75/pi/patches/hzeller-row-pacing.patch && make -C lib -j4
cd ~/cubepi75/pi && rm -f pi_cube && make -j4
sudo ./pi_cube --six --web --pace --led-slowdown-gpio=2 --led-no-drop-privs
```

`--pace` schaltet die Bibliotheksoption `--led-limit-refresh-per-row` ein und setzt, wenn nicht angegeben, `--led-limit-refresh=80`. (Die Option lässt sich auch direkt angeben, wenn man `pi_cube` ohne `--pace` startet.) Das Limit muss über der langsamsten Bilddauer liegen (bei 2 Panels je Kette ca. 11,7 ms, also unter 85 Hz); bei längeren Ketten niedriger wählen (`--led-limit-refresh=60`). Ohne gepatchte Bibliothek bricht der Start mit „Unbekannte Option“ ab. Die Bibliothek ändert sich bei `git pull`, dann den Patch erneut einspielen.

**Kopieren in Threads (`--copy-threads N`, Standard 1):** Mehr als ein Kopier-Thread spart ca. 5 ms je Bild, laesst die Panels bei Vollweiss aber sichtbar unregelmaessig flimmern (am Pi 3B+ gemessen am 22.12.: 1 Thread ruhig, 2 und 3 Threads wie vorher). Vermutlich stoert der gleichzeitige Speicherzugriff den Refresh-Thread auf Kern 3. Fuer Tests der Rechenzeit (`--bench`) kann `--copy-threads 3` gesetzt werden.

**Helligkeit mit `--pace` (gemessen am 22.12., Vollweiss, 2 Panels, Helligkeit 100, Netzteil ohne Strombegrenzung, 5 V):**

| `--led-pwm-lsb-nanoseconds` | `--led-pwm-bits` | `--led-limit-refresh` | Rate | Strom |
|---|---|---|---|---|
| 130 | 11 | 80 | 80 Hz | 5,0 A |
| 170 | 11 | 70 | 70,2 Hz | 5,7 A |
| 180 | 11 | 70 | 67-70 Hz (schwankt) | 6,0 A |
| 180 | 10 | 70 | 70 Hz | 6,1 A |
| 200 | 10 | 70 | 63-64 Hz (Limit verfehlt) | 6,2 A |

Empfehlung: `--led-brightness=100 --led-pwm-lsb-nanoseconds=170 --led-limit-refresh=70` (ca. 14 % mehr Strom/Licht als 130/80, Rate haelt das Limit). Zu grosse Werte machen die Zeile laenger als den Zeitslot, die Rate faellt unter das Limit (bei 280: 44 Hz, sichtbares Flackern, das Band laeuft von den Panelkanten nach aussen). `--led-pwm-bits=10` bringt keine Helligkeit. Mehr Licht gibt es nur gegen niedrigere Auffrischrate. Immer mit `--led-show-refresh` pruefen, ob die Rate das Limit haelt. Ohne `--pace` (nur `--led-limit-refresh`) kommt das unregelmaessige Flimmern bei Vollweiss zurueck. **Vor Helligkeitsmessungen die Strombegrenzung des Netzteils pruefen**: bei 5 A Limit brach die Spannung ein und alle Werte waren falsch.

**Letzte Animation:** Ohne `--anim` startet das Programm mit der Animation, die zuletzt lief (Strg+C, Stromausfall oder Wechsel per Handy: gemerkt wird bei jedem Wechsel). Die Datei heißt `letzte_animation.txt` und liegt neben `pi_cube`; löschen = wieder Tesserakt. Mit `--anim NAME` gewinnt der angegebene Name (und wird dann der neue „letzte“). Testmuster (`test-…`, auch Vollweiß) werden nie gemerkt. Der Autostart-Dienst startet damit ebenfalls mit der letzten Animation, solange in `install_service.sh` kein `--anim` übergeben wurde.
`--web` startet einen kleinen Webserver im Programm (Port 80, `--web-port N` fuer einen anderen). Dieselbe Seite wie beim ESP: Animation waehlen, weiter/zurueck, Neustart ("Schritt"),
Helligkeit, Auto-Wechsel. Die OpenGL-Shader stehen mit "gl: ..." in derselben Liste. Das Handy muss im selben WLAN sein, die Adresse steht beim Start in der Ausgabe
und auf der Webseite.
```
sudo ./pi_cube --six --web --seconds 60 --led-slowdown-gpio=2     # --seconds = Auto-Wechsel; ohne --seconds ist er aus
./pi_cube --dry --web --web-port 8080 --six                       # Trockenlauf: ohne Panels, ohne GPIO, ohne root - zum Ausprobieren der Webseite
```
- **Aufbau der Webseite** (seit 25.12., wie die App): oben "Laeuft gerade" mit Zurueck/Weiter, Helligkeit und Auto-Wechsel, darunter Musik-Eingang und "Eigene Bilder", dann die Animationen mit Suche, Kategorien (Natur, Weltraum, Physik, Muster, Spiele, Hologramme, Licht, Shader ...) und Favoriten (Stern an der Kachel, im Browser gespeichert). Das Zahnrad oeffnet die Einstellungen: Lagesensor, WLAN, Firmware/System, Test- und Kalibriermuster. Namen und Kategorien stehen in `web_page.h` (`CAT`, `SHD`) und entsprechen der App.
- Die Webseite zeigt **keine Anmeldung**: jeder im WLAN kann den Wuerfel bedienen. Fuer zuhause gedacht, nicht ins Internet freigeben.
- Helligkeit 0..255 wie am ESP, umgerechnet auf die Bibliothek (0..100 %). Der Startwert kommt von `--led-brightness`.
- **Autostart** (nach erfolgreichem Panel-Test):
```
cd ~/cubepi75/pi && ./install_service.sh                    # Standardoptionen: --six --web --seconds 60 --led-slowdown-gpio=2 --led-brightness=50 --led-no-drop-privs
./install_service.sh "--six --web --led-slowdown-gpio=1"   # oder eigene Optionen
sudo journalctl -u cube -f                              # Ausgabe ansehen (Bilder/s, Fehler)
sudo systemctl stop cube                                # Dienst anhalten, z. B. um von Hand zu testen
./install_service.sh --remove                           # wieder entfernen
```
  Der Dienst laeuft als root ohne Rechteabgabe (`--led-no-drop-privs`), damit OpenGL und der Webserver nach dem Start sicher weiterlaufen.
  Vor Handtests `sudo systemctl stop cube`, sonst belegt der Dienst die GPIO-Pins.

## 7b. WLAN und Hotspot (ohne LAN-Kabel)

`cube-net.sh` laeuft als Dienst `cube-net` (NetworkManager, `nmcli`) und sorgt beim Start fuer das Netz:

1. Bis zu `WAIT_S` (30 s) auf das gespeicherte WLAN warten, danach alle gespeicherten WLAN-Profile einzeln hochfahren.
2. Klappt das nicht: eigener **Hotspot** (Name und Passwort aus `/etc/cube-net.conf`, 2,4 GHz, WPA2). Handy damit verbinden, Bedienung unter `http://10.42.0.1`.
3. Im Hotspot-Betrieb wird alle `RETRY_S` (600 s) das WLAN erneut versucht, aber nur, wenn gerade kein Geraet am Hotspot haengt (mit nur einer Funkeinheit geht entweder Hotspot oder WLAN-Client, nicht beides).
4. Geht das WLAN im Betrieb 60 s verloren, wird ebenfalls der Hotspot aufgemacht.
5. Im Normalbetrieb startet das Script **keine Prozesse**: Es liest nur `/proc/net/route` (Standardroute ueber wlan0 = verbunden) und wartet ohne `sleep`. Grund (gemessen am 23.12.): jeder Prozessstart, auch ein kurzer `nmcli` alle 10 s, liess das Bild im 10-s-Takt 5-6 Mal kurz flackern; ohne `cube-net` war es weg. Neue Aufrufe von `nmcli`, `ip` oder `iw` nur bei Zustandswechseln.

Der Wuerfel zeigt den Zustand beim Start (`--net-status /run/cube/net_status`, steht in den Standardoptionen von `install_service.sh`): ein **WLAN-Symbol** auf allen sechs Flaechen. Weissblau, nacheinander aufleuchtend = Suche, **gruen** = verbunden (4 s), **orange und rot durchgestrichen** = kein WLAN, Hotspot laeuft (15 s). Danach startet die letzte Animation. Eine Bedienung per Webseite beendet das Symbol sofort. Fehlt die Statusdatei (cube-net nicht installiert), startet die Animation nach 8 s ohne Symbol.

**Startzeit (gemessen am 26.12.2026, Pi 3B+, Raspberry Pi OS Lite/Trixie):** Mit drei Einstellungen sank die Zeit bis `multi-user.target` von 29,6 s auf 17,3 s, und der Wuerfel startet nach etwa 5,8 s Userspace-Zeit statt nach etwa 17 s (ohne Firmware-/Bootcode-Phase vor dem Kernel, die nicht gemessen wurde):

1. **cloud-init aus:** `sudo touch /etc/cloud/cloud-init.disabled` (nach der Ersteinrichtung nicht mehr noetig; rueckgaengig: Datei loeschen). Sparte in der Messung rund 11 s.
2. **Wuerfel wartet nicht auf `cube-net`/NetworkManager:** `install_service.sh` erzeugt `cube.service` seit Firmware 1.12 ohne `After=cube-net.service` (`Wants=` bleibt, `cube-net` startet parallel). Der Wuerfel startet dadurch nach `basic.target` statt erst nach NetworkManager (ca. 5 s Startzeit). Die Unit auf dem Pi aendert nur ein erneutes `./install_service.sh`, ein Firmware-Update fasst sie nicht an.
3. **Swap aus:** `sudo mkdir -p /etc/rpi/swap.conf.d && printf '[Main]\nMechanism=none\n' | sudo tee /etc/rpi/swap.conf.d/99-none.conf` und neu starten (rueckgaengig: Datei loeschen, neu starten). Der `rpi-swap-generator` brauchte beim Start gemessen 2,2 s, der Wuerfel startet ohne ihn etwa 2,5 s frueher. Der Pi 3B+ hat nur etwa 900 MB RAM; **das Firmware-Update kompiliert auf dem Pi** (`make -j3`). Getestet: ein Neubau von 15 Dateien (Header `pi_layout.h` geaendert) lief ohne Swap in 1:13 min durch, der freie Speicher sank nicht unter 537 MB, keine OOM-Meldung. Ein Neubau aller Dateien wurde nicht getestet.

Messen: `systemd-analyze time; systemd-analyze critical-chain cube.service`. Nicht gebracht bzw. nicht geprueft: `quiet` und `disable_splash=1` (kein Bildschirm angeschlossen, erwartet nur Zehntelsekunden).

```
cd ~/cubepi75/pi && ./install_net.sh              # Hotspot-Name Cube75, Passwort wird abgefragt (mind. 8 Zeichen); oder ./install_net.sh MeinName
./install_service.sh                         # danach noch einmal: Wuerfel startet sofort und zeigt das Symbol, wartet nicht mehr auf das Netz
./install_net.sh --status                    # Zustand, Statusdatei, letzte Logzeilen
sudo ./cube-net.sh --hotspot-test 120        # Hotspot 2 Minuten probeweise aufmachen, danach zurueck ins WLAN (SSH ueber WLAN bricht dabei ab, Kabel-SSH nicht)
sudo systemctl restart cube                  # Symbol noch einmal anzeigen (liest den aktuellen Zustand)
```
`install_net.sh` installiert bei Bedarf `dnsmasq-base` (vergibt dem Handy Adressen) und `iw` (zeigt Geraete am Hotspot) per `apt` (Internet, also vor dem Abziehen des Kabels). Das Hotspot-Passwort steht nur in `/etc/cube-net.conf` (nur root lesbar) und im NetworkManager-Profil, nicht in der Shell-Historie. Ohne `iw` wird im Hotspot nie automatisch zurueckgeschaltet. Nicht auf echter Hardware getestet: der Ablauf wurde mit einem Nachbau von `nmcli` durchgespielt.

### WLAN per Webseite aendern (`/wlan`)

Auf der Hauptseite gibt es unten den Link **WLAN**. Die Seite (`http://Cube75.local/wlan`, im Hotspot `http://10.42.0.1/wlan`) zeigt den Zustand, die Netze in Reichweite mit Signalstaerke und Schloss, gespeicherte Netze (mit "Vergessen"), "Neu suchen" und "Anderes Netz" (Name von Hand, auch versteckte Netze). Nach dem Antippen eines Netzes das Passwort eingeben, fertig; das Ergebnis (`ok` oder `fehler ...`) steht auf der Seite.

- **Ablauf:** `pi_cube` (Webserver, laeuft ohne Root-Rechte-Wechsel, `--led-no-drop-privs`) legt einen Auftrag als Datei `/run/cube/net_request` ab (`connect|forget|scan` plus Name, Passwort, `hidden`; Dateirechte 600, erst als `.tmp` geschrieben und dann umbenannt). `cube-net.sh` prueft sie alle 2 s, fuehrt den Auftrag aus und schreibt `net_result`, `wifi_list`, `wifi_saved`. Die Webseite fragt `/api/wlan` alle 3 s ab. Ist noch ein Auftrag offen, wird ein weiterer abgelehnt.
- **Pruefung:** Name 1 bis 32 Zeichen, Passwort leer (offenes Netz) oder 8 bis 63 Zeichen, keine Zeilenumbrueche; Body hoechstens 2 KB (sonst 413).
- **Falsches Passwort:** Das neue Profil wird wieder geloescht, im Hotspot-Betrieb geht der Hotspot zurueck, sonst werden die bekannten Netze neu versucht.
- **Im Hotspot:** Die Liste stammt vom letzten Suchlauf. "Neu suchen" schaltet den Hotspot ca. 10 s ab (das Handy verliert kurz die Verbindung und verbindet sich selbst neu). Beim Verbinden mit einem Heimnetz verliert das Handy den Hotspot ebenfalls; der Wuerfel ist danach unter `http://Cube75.local` bzw. seiner neuen IP erreichbar.
- **Anzeige:** Wechselt der Zustand im Betrieb (verbunden oder Hotspot), erscheint das WLAN-Symbol auf dem Wuerfel erneut (verbunden 4 s, Hotspot 8 s), danach laeuft die Animation weiter.
- **Sicherheit:** Die Seite hat **keinen Login**. Wer im selben Netz (oder am Hotspot) ist, kann das WLAN des Wuerfels aendern oder Netze vergessen. Das Passwort geht kurz als Argument an `nmcli` (fuer andere Benutzer auf dem Pi in der Prozessliste sichtbar, solange der Aufruf laeuft). Fuer ein privates Heimnetz und den Hotspot-Betrieb gedacht, nicht fuer offene Netze.
- **Nicht auf echter Hardware geprueft:** Ablauf mit Nachbau von `nmcli` getestet (falsches/richtiges Passwort, Vergessen, Suchen im Client-Modus); Suchen im Hotspot-Modus und versteckte Netze sind ungetestet.

### Firmware-Update ueber Webseite oder App (`/firmware`, seit 25.12.)
Die Pi-Software laesst sich ohne PC-Zugriff auf den Pi aktualisieren: Zip der Software (so wie `pitest.zip`) auf der Webseite `http://Cube75.local/firmware` oder in der App (Einstellungen, "Firmware des Wuerfels") waehlen. Der Pi
1. speichert die Datei und startet `cube-update.sh` als eigenen systemd-Dienst (`systemd-run`, ueberlebt den Neustart von `cube`),
2. prueft das Zip (siehe unten "Pruefung"): gueltig, nur erlaubte Dateien, vollstaendig und unveraendert laut Pruefliste `FIRMWARE.manifest`, passendes Produkt und Version,
3. kopiert den laufenden Ordner nach `<Ordner>.new` (mit `obj/`, `bilder/` und Einstellungen), legt nur geaenderte Dateien darueber und baut mit `make -j3` (nice 19, damit die Anzeige nicht stoert). Ein geaenderter Header oder ein geaendertes Makefile baut alles neu (einige Minuten), sonst nur das Geaenderte,
4. startet `./pi_cube --list` als Schnelltest, tauscht die Ordner (alt = `<Ordner>.old`) und startet `cube` neu,
5. prueft 12 s lang, dass der Dienst laeuft (gleiche PID, Webseite antwortet). Sonst wird die alte Version zurueckgetauscht (Meldung "alte Version ... wieder aktiv").

Waehrenddessen zeigt der Wuerfel die Prozentzahl gross auf allen Seiten, darunter einen Punktbalken und fuenf Schrittpunkte (Hochladen, Pruefen, Bauen, Einsetzen, Neustart); orange beim Bauen, gruen beim Neustart, rot mit "ERR" bei einem Fehler (10 s). Nach dem Neustart zeigt das Start-Logo am Ende die Version ("V1.11").
- **Herunterfahren/Neustart:** auf `/firmware` (Karte "System") und in der App (Einstellungen, "Pi herunterfahren"), jeweils mit Rueckfrage. `POST /api/power` mit Koerper `shutdown` oder `reboot`; der Pi fuehrt `systemctl poweroff`/`reboot` 2 s nach der Antwort aus. Waehrend eines Firmware-Updates wird abgelehnt. Nach dem Herunterfahren noch etwa 20 s warten, dann Strom trennen.
- **Version:** nur in `anim/version.cpp` (`kVersion`, "HAUPT.NEBEN", hoechstens 4 Zeichen). Sie steht in `/api/state` (`ver`), auf `/firmware` und in der App.
- **Zustand:** `/run/cube/fw_status` (eine Zeile `PHASE PROZENT Text`), Log `/var/tmp/cube-fw/update.log`. Ein Lauf, dessen Statusdatei 40 s nicht angefasst wurde, gilt als abgebrochen.
- **Pruefung vor dem Bauen** (`cube-update.sh`, Test: `test_update.sh`): Das Zip muss mit `./make_firmware.sh [ausgabe.zip]` erstellt sein; es legt `FIRMWARE.manifest` bei (Format `CubePi75-Firmware 1`, `product CubePi75`, `version X.Y`, dann je Datei SHA256 und Pfad). Der Pi lehnt ab bei: beschaedigtem Zip, `..`/absoluten Pfaden, Verknuepfungen, Sonderzeichen oder Leerzeichen in Dateinamen, Dateien ausser Quelltext/Skripten/Bildern/Doku (`.cpp .h .sh .md .png .py .xml .svg .patch .bat`, `Makefile`; also keine fertigen Programme), mehr als 800 Dateien, Einzeldatei > 8 MB oder entpackt > 40 MB, zu wenig freiem Speicher, fehlender Pruefliste, anderem Produkt, Version in Pruefliste ungleich `kVersion`, veraenderten, fehlenden oder zusaetzlichen Dateien (SHA256) und gleicher Version ohne Aenderung ("schon installiert"). Aeltere Versionen werden angenommen (Zurueckspielen geht). **Grenze:** Die Pruefsummen schuetzen vor Uebertragungsfehlern, Verwechslungen und Basteleien, nicht vor Absicht: wer ein Zip selbst baut, schreibt auch die passende Pruefliste (dafuer waere eine Signatur noetig).
- **Von Hand:** `sudo ./cube-update.sh /pfad/zu/pitest.zip`. Der Pfad der Matrix-Bibliothek ist `~/rpi-rgb-led-matrix` des Ordnerbesitzers (anders: `CUBE_RGB_LIB=...`).
- **Erster Einsatz:** Die erste Version mit dieser Funktion muss wie bisher von Hand installiert werden (`unzip`, `make`, `systemctl restart cube`). Danach geht alles ueber die Webseite oder die App. `pi_cube` muss als root laufen (so installiert es `install_service.sh`).
- **Sicherheit:** Das Zip enthaelt Quelltext, der als root gebaut wird. Es gibt wie bei der ganzen Weboberflaeche keine Anmeldung: jeder im selben WLAN kann ein Update einspielen. Fuer ein fremdes WLAN den Hotspot-Zugang schuetzen (WPA2-Passwort) und den Würfel nicht ins Internet stellen.

### Hologramme (`hologramm`, `holoformen`, `holoraster`, seit 24.12.)

Drei Animationen mit Hologramm-Look (Datei `anim/holo.cpp`). Der Wuerfel ist ein Oberflaechendisplay, deshalb ist das keine echte Tiefe: Ein Punkt im Raum wird vom Wuerfelmittelpunkt aus auf die Haut projiziert (wie beim `tesserakt`). Von aussen sieht man leuchtende Linien, die ueber Flaechen und Kanten wandern. Gemeinsam (Klasse `HoloBase`): Cyan mit weissen heissen Kanten, feine Scanlines, ein heller Balken, der von unten nach oben durchlaeuft, kurzes Flackern, gelegentliche Stoerungen (ein waagerechter Streifen verrutscht kurz, Farbsaum rot/blau) und eine Tiefenwirkung durch Helligkeit. "Oben" folgt der Schwerkraft (`--imu`): Die Erde dreht sich um die Hoehenachse, der Boden liegt unten.

- `hologramm`: **Erdkugel** mit Laengen- und Breitenkreisen (alle 30 Grad), Kontinenten (gepunktete Flaeche, helle Kuestenlinie) und Polen. Die Karte ist eine eingebettete Land/Meer-Maske (256 x 128 Bit, `anim/earth_data.h`), erzeugt mit `tools/make_earth.py` aus dem Paket `global-land-mask`. Die Karte liegt als Wuerfelkarte auf der Haut (je Zelle Land/Meer); fuer jedes Bild wird fuer jede Zelle die Richtung in Erdkoordinaten gedreht und in der Karte nachgeschlagen. Dreht sich in ca. 21 s einmal.
- `holoformen`: **Pyramide** (mit drei Schnittkonturen), **Ikosaeder** (mit kleinerem Ikosaeder darin) und **DNA-Doppelhelix** (mit Sprossen), alle 10 s Wechsel mit Einblenden (flackernd, waechst). Zwei Kopien auf gegenueberliegenden Seiten kreisen langsam um die Hoehenachse und drehen sich. `status()` nennt die aktuelle Form.
- `holoraster`: **Gitterboden** unter dem Mittelpunkt in Perspektive (Raster wandert), Datenpakete laufen auf den Gitterlinien, am Horizont eine Leuchtlinie, darueber 36 senkrechte **Datenstroeme**, an denen Pakete fallen.
- Rechenaufwand (PC, ein Bild): Erde ca. 0,9 ms, Gitterboden ca. 1,1 ms, Formen unter 0,3 ms; auf dem Pi 3B grob 5- bis 8-mal so viel (ungemessen). Test: `test_holo`. Was nicht geprueft ist: Aussehen auf dem echten Wuerfel (Helligkeit, Linienbreite) und die Wirkung der Stoerungen.

### Favoriten (`--favoriten`, seit 24.12.)

Mit `--favoriten` laeuft der automatische Wechsel nur durch den Favoriten des Autors (Liste `kFav` oben in `pi_cube.cpp`): physarum, schaltkreis, spirograph, attraktor, stroemung, galaxie, sterne, regen, schwarzesloch, aurora (CPU) und die Shader plasma, feuer, logo, matrix, galaxie, sterne, kern (Shader nur mit OpenGL-Build). Alles andere bleibt von Hand waehlbar (Webseite). Mit `--web` ohne `--seconds` sind es 30 s je Eintrag, am Handy aenderbar. Ohne `--web` zeigt `--favoriten` dieselbe gemischte Liste (CPU und Shader) und braucht kein `--gl`. Liste aendern: `kFav` bearbeiten, neu bauen.
Im Dienst: `sudo sed -i 's|--net-status /run/cube/net_status|--net-status /run/cube/net_status --favoriten --seconds 30|' /etc/systemd/system/cube.service && sudo systemctl daemon-reload && sudo systemctl restart cube`

### Generatives und Technik (`reaktion`, `lorenz`, `voronoi`, `glasfaser`, `reaktorkern`, seit 24.12.)

Datei `anim/gen.cpp` (Basisklasse `SkinShow`), Test `./test_gen`.

- `reaktion`: **Gray-Scott-Reaktion-Diffusion** auf der Haut (ueber alle Kanten): Streifen, Labyrinth, Loecher, Punkte; alle 70 s neues Muster mit eigener Farbpalette (blau, orange, gruen, magenta, tuerkis). Die Werte (f, k) sind in `kPresets` und wurden in numpy getestet (die klassischen "Zellteilungs"-Werte sterben bei dieser Gittergroesse aus). 4 Rechenschritte je Bild (bei langsamen Bildern 2). **Schuetteln** und **Ton** saeen neue Keime.
- `lorenz`: drei leuchtende Faeden im **Lorenz-Attraktor** (Schmetterling), von der Wuerfelmitte aus auf die Haut projiziert, Spur ca. 14 s mit Farbverlauf (blau, magenta, orange), der Attraktor dreht sich langsam um die Hochachse; die Faeden starten fast gleich und laufen auseinander. **Schuetteln** macht schneller.
- `voronoi`: 22 wandernde Zellkerne, Zellen mit leuchtender Membran, farbigem Plasma und hellem Kern, die Zellen "atmen". **Schuetteln** beschleunigt die Wanderung.
- `glasfaser`: 24 Knoten mit je 3 Leitungen (Grosskreisbogen) als dunkles Netz, 36 Lichtpulse (cyan/magenta/gelb/weiss) rasen hindurch und waehlen an jedem Knoten eine neue Leitung, der Knoten blitzt auf. **Schuetteln**/**Ton** machen schneller, Beat laesst alle Knoten aufblitzen.
- `reaktorkern`: Zyklus 42 s: Der Kern heizt 30 s lang auf (von Anfang an sichtbar, Impulse laufen durch die Fugen) (Hitze scheint durch die Fugen der 8x8-Metallbloecke: dunkelrot, orange, gelb, weiss), 8 s Alarm (Fugen pulsieren), dann 4 s Kuehlwelle (blau-weisse Front von oben nach unten, dahinter blaues Nachleuchten); danach von vorn. **Schuetteln** heizt 4x schneller.

### Musik vom Windows-PC (`--audio-udp`, seit 25.12.)
Der Pi hat keinen Audio-Eingang. Statt eines Mikrofons schickt der Windows-PC den Ton, der gerade aus seinen Lautsprechern kommt, per UDP an den Wuerfel; die vorhandene Analyse (`anim/audio.cpp`) macht daraus Lautstaerke, 16 Frequenzbaender und Beat.
- **Pi:** `pi_cube ... --audio-udp 9876 [--audio-delay MS]` (im Dienst: `sudo sed -i 's|--net-status /run/cube/net_status|--net-status /run/cube/net_status --audio-udp 9876|' /etc/systemd/system/cube.service && sudo systemctl daemon-reload && sudo systemctl restart cube`). Auf der Webseite erscheint die Karte "Musik-Eingang" (wartet auf Ton / empfaengt Ton, Knopf zum Ein-/Ausschalten). Ohne Strom werden Lautstaerke und Baender 0 (nach 1 s).
- **Windows:** einmalig `py -m pip install pyaudiowpatch numpy`, dann `tools\cube_audio.bat` (Doppelklick) oder `py tools\cube_audio.py [--host IP] [--port 9876] [--device NAME] [--list] [--test]`. `--test` schickt einen synthetischen Takt statt der Aufnahme (prueft nur die Verbindung). Aufgenommen wird der Standard-Lautsprecher per WASAPI-Loopback (Lautstaerke des PCs egal).
- **Paket:** `AUD1` + int16 little-endian, 16 kHz mono, 320 Samples (20 ms) je Paket, UDP, Port 9876. Fremde Pakete werden ignoriert.
- `--audio-delay MS` haelt den Ton vor der Analyse zurueck, falls das Bild dem Ton voraus ist (z. B. Bluetooth-Lautsprecher am PC).
- Weitere Musik-Animationen (Datei `anim/musicfx.cpp`, Test `test_musicfx.cpp`; alle bleiben auch ohne Ton lebendig, Kategorie "Musik" in App und Webseite):
  `musikschock` (Schockwelle: jeder Schlag schickt einen Ring von der obersten Ecke ueber alle Flaechen nach unten), `musikfall` (Spektrogramm-Wasserfall: die letzten Sekunden der 16 Baender fliessen in Fallrichtung ueber die Kanten, Schlaege als helle Querlinien), `musikfluessig` (Fluessigkeit: der Pegel bestimmt die Fuellhoehe, Baesse und Hoehen machen Wellen, die Oberflaeche folgt dem Lagesensor, Schuetteln und Schlaege lassen es schwappen), `musikwarp` (Sternenflug von der obersten Ecke nach aussen, Bass = Geschwindigkeit), `musikmandala` (sechszaehlige Blume um die obere und untere Ecke, die Baender bestimmen die Blattlaengen), `musikfeuerwerk` (jeder Schlag zuendet eine Kugel im Innern, die Funken treffen die Haut und sinken nach dem Lagesensor), `musikbass` (auf jeder Flaeche pumpt ein Lautsprecher mit Ringen), `musikplasma` (drehende Farbwolke im Raum: Bass = Tempo, Mitten = Massstab, Hoehen = Farbe), `musikleben` (Spiel des Lebens, jeder Schlag saet eine Kolonie), `musikwelle` (Oszilloskop mit Nachleuchten, die 16 Baender als Sinuswellen).
  Rechenzeit je Bild am PC 0.2 bis 1.4 ms (`test_musicfx` gibt sie aus); auf dem Pi 3B+ noch nicht gemessen (`./pi_cube --anim musikfeuerwerk --bench`).
- Darauf reagieren (CPU-Animationen): `musik` (Balken nach Hoehe), `musikkreis` (auf jeder Flaeche derselbe bunte Ring: die 16 Baender schlagen als Zacken nach aussen aus, Bass unten, Hoehen oben, links/rechts gespiegelt; Farbton laeuft mit dem Winkel und dreht sich, Schlag = Blitz und Farbsprung, Lautstaerke laesst den Grundradius atmen; ohne Ton ein ruhiger Regenbogenring; `test_ring.cpp`), `plasmakugel`, `aurora`, `sternenstaub`, `supernova`, `planet`, `sternschnuppen`, `reaktion`, `glasfaser` u. a. Die OpenGL-Shader bekommen noch keinen Ton.

### Sternenstaub (`sternenstaub`, seit 24.12.)
1500 glitzernde Staubkoerner treiben um den Wuerfel, ziehen sich in Streifen zu einer Figur zusammen, halten sie funkelnd und zerstieben wieder. Ablauf je Figur 21 s: 2,5 s Staub, 6 s Sammeln (die Koerner starten gestaffelt), 7 s Figur, 4,5 s Zerfallen, 1 s Pause. Figuren der Reihe nach: Herz, Stern, Mond, Weihnachtsbaum, Katze, Schneeflocke; jede in der Mitte einer anderen Flaeche (dort gibt es keine Verzerrung an Kanten), aufrecht zur Schwerkraft. **Schuetteln** (ab 4 s im Durchlauf) laesst die Figur sofort zerstieben; Lautstaerke verstaerkt das Funkeln. Neue Figuren: `StarDust::inside()` und `colour()` in `anim/dust.cpp` (Figur als Ja/Nein-Funktion auf -1..1, Farbe je Korn), dazu `kFigures` erhoehen.
- Rechenaufwand (PC, ein Bild): 0,3 / 0,4 / 1,2 / 0,2 / 0,9 ms.

### Weltraum (`supernova`, `planet`, `sternschnuppen`, seit 24.12.)

Datei `anim/cosmos.cpp` (Basisklasse `SkinShow`, jede Zelle wird berechnet), Test `./test_cosmos`.

- `supernova`: Zyklus 36 s. Ein Stern an zufaelliger Stelle pulsiert immer schneller (7 s), kollabiert, blitzt weiss auf (alle Flaechen) und eine Druckwelle laeuft ueber den ganzen Wuerfel (Front weiss-gelb, dahinter Nebel rot/magenta/blau/tuerkis, bleibt als schwaecherer Rest), im Zentrum ein Pulsar. Neuer Stern an neuer Stelle. **Schuetteln** zuendet den Stern vorzeitig.
- `planet`: Gasriese mit Ringen (Cassini-Teilung), Jupiter mit rotem Fleck, Eisriese mit duennen Ringen; Baender, Lichteinfall, Atmosphaerenrand, ein Mond kreist (verdeckt vom Planeten). Wandert waagerecht um den Wuerfel (eine Runde ca. 90 s), danach wechselt die Art.
- `sternschnuppen`: kurze, schnelle Sternschnuppen (weiss/gelb, manche gruenlich) und alle ca. 20 s ein grosser, langsamer Komet mit Koma und zwei Schweifen (blau und warm). **Schuetteln** = Meteorschauer, Ton (Beat) loest 3 Schnuppen aus.
- Rechenaufwand (PC, ein Bild): 0,7 / 0,7 / 0,15 ms.

### Eyecatcher (`plasmakugel`, `schwarzesloch`, `auge`, `aurora`, seit 24.12.)

Drei Animationen, die jede Zelle der Haut selbst berechnen (Datei `anim/eyecatch.cpp`, Basisklasse `SkinShow`; "oben" folgt der Schwerkraft mit stabiler Achsenwahl, `stable_basis` aus `holo.h`).

- `plasmakugel`: wie die Retro-Plasmakugel, **Ausgangspunkt ist die Wuerfelmitte**: An 8 gleichmaessig verteilten Stellen der Haut kommt ein heller Stamm aus der Mitte an (Wurzel mit Leuchten), dort teilt er sich in 3 Aeste, die sich langsam tanzend zur Flaeche verteilen (Laenge und Richtung gleiten, ruhiges Wabern) und in einem leuchtenden Fleck enden. Die Wurzeln wandern langsam um die Hochachse. **Schuetteln**: 5 statt 3 Aeste, alles schneller, dazu Knistern (kurze Blitze). **Ton** (`beat_id`, Lautstaerke): alles blitzt auf.
- `schwarzesloch`: Schwarzer Schatten mit duenner Photonenring-Linie, leuchtende Akkretionsscheibe (innen weissgelb, aussen orange bis dunkelrot, eine Seite heller, drehende Streifen), Halo des gebogenen Scheibenbilds und ein Sternenhimmel, dessen Sterne am Loch verzerrt und heller werden. Das Loch wandert langsam waagerecht um den Wuerfel (ca. 1 Umlauf in 50 s), die Scheibe liegt waagerecht zur Schwerkraft. Schuetteln laesst die Scheibe aufflackern.
- `aurora`: **Polarlicht**: zwei wellige Lichtvorhaenge (gruen, oben blaulich/violett, hellerer Unterrand) schweben mit senkrechten Strahlen langsam um den Wuerfel, dahinter funkelnde Sterne; "oben" folgt der Schwerkraft, unter dem Horizont bleibt es dunkel. **Schuetteln = Sonnensturm**: heller, schneller, hoehere Wellen, rosa-rote Unterkante (klingt in ca. 3 s ab); **Musik** (seit 25.12.): Lautstaerke treibt den Sturm (heller, schneller, rosa Unterkante), Bass hebt die Wellen und die Helligkeit, Mitten beschleunigen die Strahlen, Hoehen lassen die Sterne funkeln, jeder Schlag blitzt kurz auf.
- `auge`: riesiges Auge auf der obersten Ecke (ueber den drei oberen Flaechen): Lider, Lederhaut mit Adern, Iris mit Fasern (Farbe blau/gruen/braun/grau, `reshuffle` wechselt), Pupille, Glanzlichter. Es blinzelt alle 2,5-7 s, der Blick springt zufaellig umher, folgt dem **Kippen** und die Pupille weitet sich beim **Schuetteln** (Blick wird hektisch).
- Rechenaufwand (PC, ein Bild): Plasma ca. 0,15 ms, Schwarzes Loch ca. 0,8 ms, Auge ca. 0,7 ms; Test `./test_eye`.

### Eigene Bilder und Logos (`bild`, seit 25.12.)

Eigene Bilder und GIFs lassen sich ueber die Webseite (Bereich „Eigene Bilder und Logos“) oder die App hochladen. Sie liegen im Ordner `~/cubepi75/pi/bilder/` (bis zu 40 Stueck, bleiben nach Neustart erhalten) und werden ueber die Animation `bild` (Anzeige „Eigene Bilder“) gezeigt. Beim Hochladen und Antippen wird sofort dorthin umgeschaltet. Ohne Bild wird `bild` im Auto-Wechsel uebersprungen.

Darstellung je Bild (Zahl `mode` in der Schnittstelle):

| Name (Web/App) | `mode` | Wirkung |
|---|---|---|
| Rundum | 0 | Bild laeuft rundherum um den ganzen Wuerfel (Laengen/Breiten, Pole oben und unten gestaucht). |
| Um die Ecke | 1 | Szene wird entlang der Raumdiagonale auf die Ecke projiziert (um eine Ecke gewickelt). |
| Jede Seite | 2 | Ganzes Bild aufrecht auf jeder Flaeche (Quadrat in der Raute, ca. 44 x 44 Pixel). |
| Aufrecht | 3 | Wie Rundum, aber an der Schwerkraft ausgerichtet (braucht `--imu`; ohne IMU = Rundum). Drehung um die senkrechte Achse ist nicht erkennbar. |

„Fuellen“ schneidet zu, „Einpassen“ zeigt das ganze Bild mit schwarzem Rand (Rundum/Aufrecht: Hoehe = 180 Grad, Breite nach Seitenverhaeltnis, rundherum wiederholt).

Farbe je Bild (`fx`): 0 Original, 1 Invertiert, 2 Schwarzweiss, 3 Einfarbig (Helligkeit des Bildes in der Farbe `col`, Hex `rrggbb`). Wird beim Anzeigen gerechnet, die Bilddatei bleibt unveraendert. Dateien aus der ersten Fassung (`CIM1`) werden beim Start automatisch umgeschrieben.

Bewegung je Bild (`mv`, seit 26.12.): 0 Keine, 1 Drehen, 2 Wippen, 3 Staub, 4 Explosion, 5 Wirbel, 6 Glitch, 7 Wellen, 8 Pulsieren, 9 Glanz, 10 Zufall (wechselt von selbst zwischen den Effekten). Die Effekte werden auf das fertig berechnete Bild gelegt und gelten deshalb fuer alle Darstellungen, Farben und GIFs. Staub, Explosion, Wirbel und Glitch laufen als Ablauf mit Pause: Das Bild steht ein paar Sekunden, loest sich auf, ist kurz weg und baut sich wieder auf. Drehen, Wippen, Wellen, Pulsieren und Glanz laufen ununterbrochen. Jeder Ablauf beginnt mit dem unveraenderten Bild. Rechenzeit der Effekte auf dem Pi 3B+ (gemessen 26.12. mit `--bench`): im Mittel 4 bis 9 ms, hoechstens 11 ms je Bild (Budget bei 75 Hz: 13,3 ms). Beispiele: [Galerie](../docs/GALERIE.md). Die Bilddateien tragen jetzt den Kopf `CIM3` (52 Byte, Bewegung bei Byte 48); aeltere Dateien (`CIM1`, `CIM2`) werden beim Start automatisch umgeschrieben.

GIFs laufen mit ihren Bilddauern (maximal 100 Bilder, laengste Seite 128 Pixel, Datei bis 12 MB). Standbilder werden vom Handy/Browser auf hoechstens 256 Pixel verkleinert und als RGB geschickt.

Schnittstelle (alle unter `/api/img/`): `list` (GET), `up` (POST, Query `name`, `mode` 0-3, `fit` 0/1, `fx` 0-3, `mv` 0-10, `col`, `kind=rgb&w=&h=` oder `kind=gif`, Rumpf = Rohdaten), `show?id=`, `set?id=&mode=&fit=&fx=&mv=&col=&name=`, `del?id=`, `thumb?id=` (BMP). Der Zustand `/api/state` enthaelt `"img"` (gezeigtes Bild).

### Pac-Man (`pacman`, neu gebaut am 26.12.)

- **Wie im Original, auf einer Flaeche.** Ein Labyrinth mit Waenden (dünne blaue Linien), Geisterhaus mit rosa Tuer, Tunnel links/rechts, 172 Punkten und 4 blinkenden Kraftpillen. Das Feld hat 19 x 21 Kacheln zu je 3 Pixeln (57 x 63 Pixel, seit 1.35) und fuellt das ganze 64 x 64 Panel; es liegt an den Panelachsen und erscheint daher von aussen um 45 Grad gedreht (`anim/gameaxes.h`: die Spielachsen zeigen nach rechts unten und links unten, Steuerkreuz rechts = Spielrichtung rechts). Die Meldungen READY! und GAME OVER stehen aufrecht. Punktestand, Stufe, Leben (kleine Pac-Man) und die Frucht der Stufe stehen gross auf der Nachbarflaeche (Spiel auf 0, 2 oder 4, Anzeige auf 1, 3 oder 5). Die uebrigen Flaechen bleiben dunkel. Die frueheren Varianten `pacmanunten` und `pacman6` gibt es nicht mehr; die Namen laufen als stille Aliase weiter (gespeicherte Zeitplaene), zeigen aber den normalen Pac-Man.
- **Ablauf wie im Original:** "READY!", Pac-Man frisst Punkte (10) und Kraftpillen (50). Vier Geister mit eigener Jagdweise: Blinky (rot) jagt, Pinky (rosa) zielt vier Kacheln voraus, Inky (cyan) zielt ueber Blinky, Clyde (orange) zieht sich in der Naehe in seine Ecke zurueck. Sie wechseln zwischen Zerstreuen (Ecken) und Verfolgen (7/20/7/20/5/20/5 s), biegen nur an Kreuzungen ab und kehren nie um (ausser beim Phasenwechsel und bei der Kraftpille). Kraftpille: Geister werden blau und zufaellig, die letzten 2 s blinken sie weiss; gefressene Geister geben 200/400/800/1600 Punkte (kurz eingeblendet), laufen als Augen ins Geisterhaus zurueck und kommen wieder heraus. Fruechte (Kirsche usw., 100 bis 5000 Punkte je Stufe) erscheinen nach 40 und 100 gefressenen Punkten fuer 9,5 s in der Mitte. Ein Extraleben bei 10000 Punkten. Drei Leben (Mund schliesst sich beim Fangen), dann "GAME OVER" und ein neues Spiel. Alle Punkte gefressen: Waende blinken weiss, naechste Stufe (Geister schneller, Fluchtzeit kuerzer).
- **Steuerung: Controller** (Steuerkreuz oder Stick, vier Richtungen). Ein Abbiegewunsch wird kurz gemerkt und an der naechsten Kreuzung ausgefuehrt; Umkehren geht jederzeit. **L/R** verlegen das Spiel auf die naechste/vorige Spielflaeche (0, 2, 4). Ohne Controller spielt ein Autopilot (Punkte suchen, Geistern ausweichen, bei Kraftpille Geister jagen); im Rechnertest ueber 300 s kommt er auf rund 5000 Punkte.
- `status()` meldet Stufe, Punkte und Leben im Log. Alle Werte (Geschwindigkeiten, Zeiten, Farben) stehen in `anim/pacman.h` und `anim/pacman.cpp`. **Nicht getestet:** das Aussehen und die Balance auf dem echten Wuerfel (nur Rechnertests `test_pacman` und Vorschaubilder; die Pixel liegen auf einem um 45 Grad gedrehten Raster, daher kann es kantiger wirken als im Vorschaubild).
- Start: `--anim pacman`, in der Web-Auswahl "Pac-Man" unter Spiele.

### Sand: Emblem, flache Fuellung, IMU

- `sand` hat in der Mitte jeder Flaeche das CubePi75-Logo (isometrischer LED-Wuerfel in Violett, Blau und Orange, gedimmt) als Hindernis; so sieht man, wo der Sand ausweicht. Das 40x40-Bild kommt aus `tools/make_emblem.py` (nutzt `logo/make_logo.py`) und steht in `anim/emblem.h`. Auf den unteren Flaechen liegt es genau dort, wo sich der Sand sammelt: er fuellt nur die freien Felder um das Emblem und sieht aus wie Streifen an den Kanten. `sandflach` ist dieselbe Animation **ohne Emblem**: Der Sand fuellt die untere Ecke als Dreieck bis zu einer waagerechten Oberkante, wie Wasser.
- Ruhende Koerner werden zusaetzlich ausgeglichen (`Sand::settle`): erst rutschen sie in das tiefste freie Nachbarfeld, dann wird aus Koernerzahl und Tiefenverteilung die Fuellhoehe berechnet, und Koerner deutlich darueber werden in freie Felder darunter versetzt (8 Paare je Schritt, Liste alle 8 Schritte neu). Ohne das bleiben verirrte Koerner an den oberen Flaechen liegen und Kantenstreifen stabil. Kosten: ca. 0,07 ms je Schritt auf dem PC (auf dem Pi ungemessen, ca. 5- bis 8-mal so viel).
- `Sand::set_inputs` uebernimmt Schwerkraft und Schuetteln vom IMU (oder der simulierten Bewegung); vorher hat sich der Sand nie danach gerichtet.

## 7c. Uhr und Wetter aus dem Internet (seit 1.17)

**Uhr (`digitaluhr`):** wechselt zwischen den Seiten *Uhrzeit* (HH:MM mit blinkendem Doppelpunkt und Sekundenband), *Datum* (Wochentag-Kuerzel und TT.MM.) und *Temperatur* (Aussentemperatur, farbig nach Temperatur; nur wenn Wetterdaten da sind). Zwischen den Seiten loest sich die Anzeige mit einem waehlbaren Uebergang auf und baut die naechste Seite neu auf: Ueberblenden, Staub, Explosion, Wirbel, Glitch oder Zufall (gleiche Effekte wie bei den Bildern). Seiten, Sekunden pro Seite und Uebergang stellt man in der Webseite (Karte "Uhr und Wetter") oder in der App (Karte "Uhr und Wetter") ein. Nachts (22 bis 6 Uhr) ist die Uhr gedimmt. Die Zeit kommt von der Systemzeit des Pi (siehe oben).

**Wetter (`wetter`):** Szene (sonnig, wolkig, Regen, Schnee, Gewitter, Nebel) und eine Tafel auf den drei oberen Flaechen, die abwechselnd *Temperatur* (grosses Wettersymbol der aktuellen Lage), *Tief/Hoch* (Thermometer), *Regenwahrscheinlichkeit* (Tropfen), *Wind* (Windsymbol, Richtung und km/h) und seit 1.25 *Morgen* (Symbol der Wetterlage von morgen, Tief/Hoch und Regenwahrscheinlichkeit; die Vorhersage kommt mit demselben Abruf, `forecast_days=2`) zeigt. Auf der Digitaluhr hat die Seite *Temperatur* seit 1.25 ebenfalls das Wettersymbol (Zahl, darueber das Symbol, darunter "AUSSEN"). Tief/Hoch, Regen, Wind und Morgen lassen sich einzeln abschalten; Sekunden pro Seite und Abrufintervall (5 bis 120 min) sind einstellbar. Ohne Ort zeigt die Tafel "ORT --", mit Ort aber ohne Daten (kein Netz) "OFFLINE --".

**Symbol (seit 1.18):** Auf der Temperaturseite steht ueber der Zahl ein Wettersymbol, das zur Wetterlage passt und sich leicht bewegt: Sonne mit drehenden Strahlen, Wolke mit Sonne, Wolke mit fallendem Regen, Schnee, Gewitter mit Blitz, Nebel mit gleitenden Streifen. Gezeichnet wird es in `anim/clockviz.cpp` (`weather_icon`, Vektorformen mit weichen Kanten, keine Bilddateien). Vorschaubilder: `GIF_SCENE=0..5 tools/gifgen wetter ...`.

**Datenquelle:** [Open-Meteo](https://open-meteo.com/) (kostenlos, ohne Anmeldung; Wetterdaten: Open-Meteo.com, CC BY 4.0). Der Pi ruft per `curl` (bei Raspberry Pi OS Lite vorhanden, sonst `sudo apt install curl`) die Vorhersage fuer die eingestellten Koordinaten ab und sucht Orte ueber die Open-Meteo-Geocoding-Schnittstelle. Es gehen nur der eingegebene Suchbegriff beziehungsweise Breite/Laenge ins Netz, keine weiteren Daten. Der Pi braucht dafuer WLAN mit Internet.

**Ort einstellen:** Webseite oder App: Ortsname oder Postleitzahl eingeben, "Suchen", Treffer antippen. Der Pi merkt sich den Ort in `uhrwetter.cfg` (neben dem Programm, Textdatei `schluessel=wert`), zusammen mit allen anderen Einstellungen. Schnittstelle (fuer Skripte): `GET /api/live`, `GET /api/live/search?q=...`, `POST /api/live/set?place=..&lat=..&lon=..&minmax=0|1&rain=0|1&wind=0|1&tomorrow=0|1&wpage=3..30&refresh=5..120&pages=1..7&cpage=3..60&fx=0|3|4|5|6|10`, `POST /api/live/refresh`. Code: `anim/netweather.*` (Abruf im Hintergrundfaden, Parser), `anim/livecfg.*` (Einstellungen), `anim/liveweb.*` (Schnittstelle), `anim/minijson.h`; Tests `test_netweather.cpp` und `test_clockviz.cpp` (ohne Netz, mit Beispielantworten).

**Grenze:** Der Abruf der echten Open-Meteo-Antworten wurde bei der Entwicklung nicht von einem Rechner mit Internetzugang aus getestet; Format und Felder stammen aus der Dokumentation von Open-Meteo. Bitte am echten Wuerfel pruefen (Ortssuche, "Wetter jetzt abrufen").

## 7d. Timer, Wecker, Zeitplan und Sanduhr (seit 1.20, Zeitplan seit 1.22)

**Sanduhr (`sanduhr`):** klassische Sanduhr mit bunten Sandkoernern, auf allen sechs Flaechen aufrecht. Der Sand ist ein Zellautomat (Koerner fallen, rutschen schraeg ab, bilden unten einen Kegel; die Engstelle laesst nur so viele Koerner durch, wie die Zeit freigibt). Aussehen: *Bunt*, *Schichten* (Regenbogen) oder *Einfarbig* (Bernstein). Laeuft ein Timer als Sanduhr, rieselt der Sand genau so lange wie der Timer; sonst laeuft eine Vorfuehrung mit der eingestellten Dauer (5 bis 600 s in Webseite/App) und beginnt danach von vorn. Das Glas fuellt die ganze Flaeche (Trichter unten, runde Kolben oben, begrenzt von der Raute einer Flaeche); die Fuellung waechst mit der Dauer (45 bis 70 % der oberen Kolbenhaelfte).

**Timer (`timer`):** grosse Restzeit `mm:ss` (ab einer Stunde `h:mm:ss`) mit Fortschrittsbalken (gruen, gelb, rot). Ohne Timer steht "TIMER" da (der automatische Wechsel ueberspringt die Anzeige dann).

**Ablauf:** Timer starten (Webseite: Karte "Timer und Wecker", App: Seite "Timer und Wecker"; Voreinstellungen 1 min bis 1 h oder eigene Minuten/Sekunden; als Sanduhr oder als Zahl). Der Wuerfel schaltet auf die Anzeige und, wenn der Timer vorbei ist und quittiert wird, zur vorherigen Animation zurueck. Waehrend ein Timer laeuft, schaltet der automatische Wechsel nicht weg. Pause, Weiter, +1 min und Stopp gehen von der Webseite/App aus.

**Wecker:** bis zu 8 Weckzeiten (Uhrzeit, Wochentage Mo bis So; ohne Wochentage klingelt er einmal und schaltet sich danach aus). Die Zeit ist die Systemzeit des Pi (siehe Zeitzone oben).

**Alarm:** Wenn ein Timer ablaeuft oder ein Wecker klingelt, blinkt der ganze Wuerfel ueber jeder Animation (orange mit dunkler Schrift im Wechsel mit dunkel mit gelber Schrift, ca. 1,25 Mal pro Sekunde): "TIMER ENDE" oder "WECKER 07:30". Quittieren oder Schlummern (5 min) in Webseite oder App; ohne Quittieren hoert es nach 5 Minuten von selbst auf. Der Wuerfel hat keinen Lautsprecher, es ist ein reiner Lichtalarm.

**Nachtruhe (seit 1.23):** einfache Bedienung des Zeitplans in Webseite und App: "Wuerfel aus um 22:00, wieder an um 06:30", optional nur an gewaehlten Abenden und mit Helligkeit/Animation am Morgen. Sie belegt die Zeitplan-Regeln 6 (aus) und 7 (an, Wochentage um einen Tag verschoben); "Weitere Zeitregeln" zeigt nur die Regeln 0 bis 5.

**Zeitplan (seit 1.22):** bis zu 8 Regeln "ab Uhrzeit" (Uhrzeit, Wochentage, ohne Wochentage jeden Tag). Eine Regel schaltet den Wuerfel entweder **aus** (alle Flaechen dunkel) oder **an**, optional mit Helligkeit (10 bis 100 %) und einer festen Animation (leer = unveraendert). Die Regel wird einmal zur Startzeit angewendet; die zuletzt begonnene Regel gilt auch nach einem Neustart des Pi und nach einem Zeitsprung (z. B. NTP-Korrektur) von mehr als 5 Minuten (es wird bis zu 7 Tage zurueckgeschaut). Bedienung per Webseite oder App (Animation, Weiter, Helligkeit) schaltet einen dunklen Wuerfel sofort wieder an; die naechste Regel greift trotzdem zu ihrer Zeit. Ein Alarm blinkt auch bei dunklem Wuerfel. Ein laufender Timer wird von einer Regel nicht durch eine Animation ersetzt. Beispiel: 22:00 aus, 06:30 an mit 50 % und Digitaluhr.

**Speicherung:** Wecker, Zeitplan (Zeilen `plan0=an,h,m,tage,aus,hell,anim` ...) und Sanduhr-Einstellungen stehen in `wecker.cfg` (neben dem Programm, Textdatei). Ein laufender Timer ueberlebt keinen Neustart.

**Schnittstelle (fuer Skripte, auch per GET):** `GET /api/alarm` (Status), `POST /api/timer/start?s=1..359999&view=sanduhr|zahl`, `/api/timer/pause`, `/api/timer/resume`, `/api/timer/stop`, `/api/timer/add?s=-3600..3600`, `/api/alarm/set?i=0..7&on=0|1&h=..&m=..&days=0..127` (Mo=1 ... So=64), `/api/alarm/clear?i=`, `/api/alarm/dismiss`, `/api/alarm/snooze?min=1..60`, `/api/sand/set?mode=0..2&dur=5..5940`, `/api/plan/set?i=0..7&on=0|1&h=&m=&days=&mode=off|on&bright=0..100&anim=<name>` (nur die angegebenen Felder aendern sich), `/api/plan/clear?i=`; der Status (`/api/alarm`) enthaelt `plans` und `blank`. Code: `anim/alarm.*` (Zustand, Wecker, Speicherung), `anim/timerviz.*` (Sanduhr, Timer-Anzeige, Alarm), `anim/alarmweb.*` (Schnittstelle); Test `test_alarm.cpp`. Vorschaubilder: `tools/gifgen sanduhr ...`.

## 7e. Home Assistant (seit 1.24)

Der Wuerfel spricht die **native API von ESPHome** (unverschluesselt, TCP-Port 6053, wird mit `--web` automatisch gestartet; `--ha-port N` aendert den Port, `--no-ha` schaltet sie ab). Er erscheint in Home Assistant wie ein ESPHome-Geraet:

- **Automatisch:** `pi_cube` legt beim Start (als root) `/etc/avahi/services/cube75-esphome.service` an (mDNS `_esphomelib._tcp`); Home Assistant meldet dann "Neu gefunden: cube75" unter Einstellungen, Geraete und Dienste. Fehlt avahi, geht es von Hand: Integration **ESPHome** hinzufuegen, Adresse `Cube75.local` oder die IP, Port 6053, kein Schluessel.
- **Entitaeten:** `Licht` (an/aus und Helligkeit; "aus" macht den Wuerfel dunkel wie die Nachtruhe, die Helligkeit bleibt gemerkt), `Animation` (Auswahlliste aller Animationen), `Nachtruhe` (Schalter; ohne vorhandene Einstellung 22:00 aus, 06:30 an, sonst die in Webseite/App eingestellten Zeiten), `Timer` (Minuten 1..180 startet einen Sanduhr-Timer, 0 stoppt ihn; Zustand = Restminuten), `Alarm` (Binaersensor, an solange Timer/Wecker klingeln), Tasten `Weiter`, `Zurueck`, `Alarm quittieren`.
- Jede Bedienung ueber Home Assistant (Animation, Weiter, Zurueck) schaltet einen dunklen Wuerfel wieder an. Aenderungen an der Webseite/App erscheinen in Home Assistant nach etwa einer Viertelsekunde.
- **Alexa:** nicht im Wuerfel, sondern ueber Home Assistant: in Home Assistant die Entitaeten fuer Alexa freigeben (Home Assistant Cloud oder die Alexa-Smart-Home-Integration). Dann gehen z. B. "Alexa, schalte Wuerfel aus", "Alexa, Wuerfel auf 30 Prozent". Ein Hue-Emulator ist nicht eingebaut.
- Pruefen ohne Home Assistant: `pip install aioesphomeapi`, dann `python3 tools/test_ha_api.py HOST 6053 80` (laeuft gegen den echten Wuerfel oder `./pi_cube --dry --web --web-port 8097 --ha-port 6055`, dann `... 127.0.0.1 6055 8097`). Bausteine: `make test_ha`.
- Auch ohne Home Assistant nutzbar: `/api/set?power=0` (dunkel) und `power=1` (wieder an) auf der Webseitenschnittstelle.
- Code: `anim/haapi.*` (Protokoll, Server, Entitaeten).

## 7f. Neue Szenen (seit 1.26): Kantenlauf, Wuerfeln, Tageshimmel, Wetterszene, Kamin, Unterwasser, Fraktal, Tetris, Pong

Neun Animationen in `anim/scenes.*`, `anim/scenes2.*` und `anim/arcade.*` (Test `test_scenes.cpp`, Vorschaubilder mit `tools/gifgen`, Uhrzeit mit `GIF_CLOCK=<Stunde> GIF_CLKSPEED=0` festhalten):

- **Hexagon (`hexagon`, Muster, seit 1.36):** Bienenwabenmuster aus leuchtenden Sechsecken (Umkreisradius 7 Pixel, Spitze oben, auf jeder Flaeche aufrecht wie die Uhr). Ueber die Waben laufen eine ringfoermige Welle von der Flaechenmitte und eine schraege Welle, der Rand jeder Wabe leuchtet heller als die Innenflaeche, und etwa jede vierzehnte Wabe blitzt kurz auf und klingt ab. Startfarbe Regenbogen; im Zufallsmodus wechselt der Farbbereich (Regenbogen, Eis, Glut, Violett, Gruen). Die Wellen sind je Flaeche versetzt, damit es nicht auf allen Seiten gleich pulsiert. Nur am Rechner und in Vorschaubildern geprueft, nicht am echten Wuerfel.
- **Kantenlauf (`kantenlauf`, Licht):** Fuenf Funken laufen mit Leuchtspur ueber die zwoelf Kanten, an jeder Ecke waehlen sie zufaellig eine der beiden anderen Kanten (nie zurueck) und lassen die Ecke aufblitzen. Die Flaechenraender leuchten schwach blau. Schuetteln macht sie schneller.
- **Wuerfeln (`wuerfeln`, Spiele):** Jede Flaeche ist eine Wuerfelseite mit Augen, gegenueberliegende Seiten ergeben 7. Eine Taste am Controller (A/B/X/Y, seit 1.30; vorher Schuetteln) oder von selbst alle 14 s laesst die Seiten 2,4 s lang durchlaufen, dann bleibt eine Augenzahl stehen. Eine ausgewuerfelte Seite leuchtet gold und gilt als Ergebnis (der Lagesensor wird hier nicht mehr gebraucht).
- **Tageshimmel (`tageshimmel`, Natur):** Himmel passend zur Uhrzeit der Anzeige (Sonnenaufgang 6:00, Untergang 18:00, keine echten Sonnenzeiten): Sonne und Mond wandern ueber den Wuerfel, Morgen- und Abendroete, nachts Sterne, tagsueber ziehende Wolken. Der Horizont liegt senkrecht zur Schwerkraft (Lagesensor); darunter liegt dunkles Wasser mit Spiegelung der Sonne. Die Wolken werden in 32 x 32 je Flaeche gerechnet, alles andere je Pixel (0,6 ms am PC, `--bench`).
- **Wetterszene (`wetterszene`, Natur):** Wie Tageshimmel, aber mit der echten Wetterlage aus dem Internet (siehe Wetter): sonnig, wolkig, Regen (Striche), Schnee (Flocken, wiegen sich), Gewitter (Regen und Blitzlicht), Nebel. Ohne Wetterdaten zeigt sie die simulierte Lage.
- **Kamin (`kamin`, Natur, seit 1.27):** Die Feuer-Simulation (`Fire`) mit niedrigeren Flammen, dunkleren Farben und einem Glutbett auf den unteren Flaechen, dessen Stellen unterschiedlich glimmen. Dazu steigen bis zu 14 Funken auf. Leichtes Flackern ueber alles.
- **Unterwasser (`unterwasser`, Natur, seit 1.27):** Tiefenverlauf von hellem Tuerkis oben nach dunklem Blau unten (oben ist, wo der Lagesensor es sagt), wandernde Lichtlinien (Kaustiken) und Lichtstrahlen in der oberen Haelfte, 30 Luftblasen, die an der Haut nach oben steigen, und vier leuchtende Quallen, die pulsieren, ruckweise gleiten und Tentakelspuren ziehen.
- **Fraktal (`fraktal`, Muster, seit 1.27):** Julia-Menge `z -> z^2 + c` auf der Kugel um den Wuerfel (stereografische Abbildung der Richtung vom Mittelpunkt, daher ohne Naht an Kanten und Ecken). `c` wandert auf dem Kreis mit Radius 0,7885 (Umlauf in rund 140 s), die Kugel dreht sich um die Raumdiagonale (rund 55 s je Umdrehung), die Farben laufen weiter. Gerechnet wird auf 32 x 32 je Flaeche alle 80 ms (48 Schritte), danach bilinear vergroessert.
- **Tetris (`tetris`, Spiele, seit 1.28):** Drei Spiele auf den Flaechen 0, 2 und 4 (10 x 20 Felder, seit 1.35 Zelle 3,1 Pixel: das Feld ist 31 x 62 Pixel gross und fuellt das ganze 64 x 64 Panel; es liegt an den Panelachsen und erscheint daher von aussen um 45 Grad gedreht); Level und Punkte stehen gross auf der Nachbarflaeche (1, 3, 5), mit Beschriftung `LEVEL` und `SCORE` (Punkte: Zeilen 40/100/300/1200 mal Level, beim Spieler dazu 1 Punkt je schnell gefallener und 2 je sofort gefallener Zeile, alle 10 Zeilen ein Level, ab Level 2 faellt es schneller, Computerspieler eingeschlossen), aufrecht von aussen lesbar wie die Uhr. Ein Computerspieler bewertet alle Drehungen und Spalten (Gesamthoehe, Zeilen, Luecken, Unebenheit) und macht in 12 % der Zuege den zweitbesten Zug, damit ab und zu ein Spiel endet (rot blinken, dann von vorn). Volle Zeilen blinken weiss.
- **Pong (`pong`, Spiele, seit 1.28):** Auch sechsmal, je Flaeche zwei Computerschlaeger mit unterschiedlichem Koennen (neu gewuerfelt bei jedem Aufschlag, deshalb gibt es Fehler). Der Ball wird bei jedem Treffer 5 % schneller (bis 62 Pixel/s), der Stand geht bis 9, dann beginnt er neu. Der Aufschlag geht zum Verlierer des letzten Punktes.

## 7g. Bluetooth-Controller fuer alle Spiele (seit 1.30)

Die Spiele (Pac-Man, Schlange, Tron, Tetris, Pong, Wuerfeln, Zauberwuerfel) nutzen den Lagesensor **nicht mehr**; der bleibt fuer die uebrigen Animationen. Gesteuert wird mit einem Bluetooth-Controller (getestet ist nur der Kern mit simulierten Tasten, siehe `test_pad.cpp`; vorgesehen ist der 8BitDo SN30 Pro im D-Input-Modus). Ohne Controller spielen alle Spiele von selbst (Pac-Man mit Autopilot, Tetris/Pong mit Computerspielern, Tron und Schlange mit ihrer KI).

**Voraussetzung:** Der Pi braucht seinen Bluetooth-Adapter (`ls /sys/class/bluetooth` zeigt `hci0`). Fehlt er, steht meist `dtoverlay=disable-bt` in der `config.txt` (siehe Abschnitt 1).

**Bluetooth-Schalter (seit 1.32):** Oben auf der Seite (und in der App in der Karte "Controller") schaltet ein Schalter das Bluetooth des Pi aus und ein (`cube-pad.sh bt-off|bt-on`: Adapter aus und `rfkill block bluetooth`; die Sperre bleibt ueber Neustarts). Ausgeschaltet gibt es keinen Controller und kein Koppeln; die Seite zeigt den Zustand aus `/sys/class/rfkill`, `GET /api/pad` liefert `"bt":1|0|-1` (an, aus, kein Adapter), `POST /api/pad?act=bt_on|bt_off` schaltet.

**Koppeln:** Web-Seite `http://<Wuerfel>/controller` (Link "Controller koppeln" auf der Startseite). Controller in den Kopplungsmodus bringen (SN30 Pro: ausschalten, **Start + B** halten bis die LED blinkt, dann die **Pair**-Taste oben 3 s halten), auf der Seite "Suchen", dann beim Controller "Koppeln". Danach verbindet er sich beim Einschalten selbst. Die Seite zeigt live, ob ein Controller da ist und welche Tasten gedrueckt sind. Dahinter laeuft `cube-pad.sh` (bluetoothctl, braucht `bluez`); der Dienst `cube` liest die Tasten direkt aus `/dev/input/event*` (er laeuft mit `--led-no-drop-privs`, also als root). `--no-pad` schaltet das ab.

**Tasten:**
- Steuerkreuz oder linker Stick: Richtung (acht Richtungen, so wie die Flaeche aufrecht von aussen gelesen wird; "oben" ist oben auf der Flaeche).
- **Start** naechste, **Select** vorherige Animation.
- **A/B** (South/East) Haupttaste, **X/Y** (West/North) Zweittaste, **L/R** wechseln bei Tetris (Spielflaechen 0, 2, 4) und Pong (alle sechs) die Flaeche, die man spielt (gold markiert); die anderen spielen weiter selbst.
- Pac-Man, Schlange, Tron: Richtung. Tron: Rad 0 ist der Spieler (blinkt), die anderen drei fahren selbst.
- Tetris: links/rechts schieben (gehalten wiederholt es), unten schneller, A/B oder oben drehen, X/Y sofort fallen. Pong: oben/unten bewegt den rechten Schlaeger. Wuerfeln und Zauberwuerfel: beliebige Haupt-/Zweittaste.

Hinweis: Bluetooth und WLAN teilen sich beim Pi 3B+ denselben Funkchip. Beim Koppeln (Suche) kann die WLAN-Verbindung kurz haken; im Betrieb stoert ein verbundener Controller das WLAN nur wenig.

## 8. Echte Auffrischrate messen
`--led-show-refresh` gibt bei jedem Durchlauf Text aus und **bremst dabei selbst** (ueber SSH deutlich): die angezeigten Hz stimmen dann nicht mit dem Betrieb ueberein. Besser:
```
sudo ./pi_cube --six --led-slowdown-gpio=2 --led-no-drop-privs --fps 1000     # "Bilder/s" = echte Auffrischrate (Rechenzeit < Periode)
```
Messwert Pi 3B+, 3 Ketten x 2 Panels, Standard (11 Bit, 130 ns, Slowdown 2): **98 Hz**. In den ersten ~15 s nach dem Start war es 61 Hz, solange die CPU noch heruntergetaktet war
(`cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor` zeigt `ondemand`; `performance` hilft, der Autostart-Dienst setzt es). Ohne `--fps` rechnet das Programm jetzt genau ein Bild
je Auffrischung (gleichmaessigster Lauf); mit `--fps 60` kann es bei ~100 Hz leicht ruckeln, weil neue Bilder nur zwischen zwei Auffrischungen erscheinen.

## 9. Erster Start mit Panel A (Inbetriebnahme)
**Vorbereitung:** Alles ausschalten. Panel A an **Port 1** des Triple Bonnet (Pfeil IN am Panel in Richtung Bonnet), Panelstrom (5 V) an Panel A. Den Pi mit dem Labornetzteil versorgen und `vcgencmd get_throttled` pruefen (muss `0x0` sein).
Den Schiebeschalter fuer die E-Adresse zunaechst so lassen, wie er geliefert wurde.
```
sudo ./pi_cube --test --seconds 8 --led-slowdown-gpio=2 --led-no-drop-privs        # alle Testmuster nacheinander, Standard-Helligkeit 50
sudo ./pi_cube --anim test-rahmen --led-slowdown-gpio=2 --led-no-drop-privs        # ein Muster dauerhaft
```
`./pi_cube --list` erklaert zu jedem Muster, worauf man achtet. Reihenfolge der Muster: balken, rot, gruen, blau, weiss, verlauf, rahmen, mitte, zeilen, spalten, schach, diagonale, lauf, weissvoll, farben (jedes Panel eine eigene Vollfarbe A rot, B gruen, C blau, D gelb, E cyan, F magenta, weisse Ecke links oben: rauschfest, zum Zuordnen von Panels beim Zusammenbau, `--anim test-farben`).
Die weisse Vollflaeche ist nur Grau 128 und die Muster mit viel Weiss (zeilen, spalten, schach) lassen die Haelfte der LEDs aus: das schont das Netzteil. Volle Helligkeit erst nach den Tests.

| Beobachtung | Wahrscheinliche Ursache | Was man probiert |
|---|---|---|
| Panel bleibt schwarz | Panelstrom aus, Kabel verkehrt herum (IN/OUT), falscher Port, Chip-Initialisierung | Strom und Pfeilrichtung pruefen, Port 1 verwenden. `--led-panel-type=FM6126A` ist voreingestellt |
| Nur halbe Hoehe, oder obere Haelfte doppelt (mitte, zeilen) | E-Adresse (Zeilen 33..64) fehlt oder falsch | Schiebeschalter am Bonnet umstellen (4. bzw. 8. Pad); sonst `--led-row-addr-type=` mit 0 bis 5 probieren (Beschreibung in der Bibliotheks-README) |
| Farben vertauscht (balken: Reihenfolge stimmt nicht) | Panel hat anderen Farbanschluss | `--led-rgb-sequence="RBG"` bzw. `"GRB"`, `"GBR"`, `"BRG"`, `"BGR"` |
| Bild verrauscht, falsche Pixel, Flackern einzelner Pixel, Fehler vor allem am Ende der Kette | Signale zu schnell fuer Kabel/Panel | `--led-slowdown-gpio=3` oder `4` (kostet Auffrischrate), kuerzere Kabel, Massekabel pruefen |
| Helle Schatten/Geisterbilder unter hellen Zeilen (lauf, rahmen) | Nachleuchten zwischen den Zeilen | `--led-pwm-lsb-nanoseconds=` etwas erhoehen (z. B. 200) |
| Flackern nur auf Handy-/Kamerabild | Auffrischrate zu niedrig fuer die Kamera | `--led-pwm-bits=10 --led-pwm-lsb-nanoseconds=100` (mehr Hz, weniger Farbtiefe); mit `--fps 1000` messen (siehe Abschnitt 8) |
| Verlauf zeigt harte Stufen | zu wenig PWM-Bit | `--led-pwm-bits=11` (Standard) pruefen, nicht kleiner stellen |
| Pi startet nach Start des Programms neu, Panel flackert im Takt | Netzteil bricht ein (Pi oder Panel) | Spannung am Pi und am Panel messen (muss bei Last stabil 5 V bleiben), dickere/kuerzere Leitungen |
| `Can't open /dev/mem` oder aehnlich | ohne `sudo` gestartet | mit `sudo` |

Erst wenn Panel A sauber ist (alle Muster in Ordnung, `get_throttled` weiter `0x0`), geht es zu mehreren Panels:
1. Panel A an Port 1, Panel B dahinter in die Kette (OUT von A nach IN von B). `--six` rechnet immer mit 3 Ketten zu 2 Panels: Ports 2 und 3 duerfen dabei leer bleiben, Panel 3..6 leuchten nicht. Mit `--six --test` die Muster ansehen.
2. Alle sechs Panels, `--anim kalibrierbild --six`: Buchstaben A..F entsprechen den Bloecken. Zeigt ein Panel den falschen Buchstaben, `chain = ...` in `pi_layout.h` anpassen (nur dort).
3. Dann Animationen: `sudo ./pi_cube --six --web`.

**Kopieren auf mehreren Kernen (`--copy-threads N`, Standard 3):** Das Umrechnen des Bildes in den Panel-Puffer (`SetPixel` für 24 576 Pixel) dauerte auf dem Pi 3B+ rund 7 ms pro Bild. Das Programm teilt die Leinwand jetzt in Spaltenbereiche und kopiert sie gleichzeitig auf den Kernen 0 bis 2 (Kern 3 bleibt dem Refresh-Thread der Bibliothek). Verschiedene Spalten berühren nie dasselbe Speicherwort, deshalb braucht es keine Sperren. `--copy-threads 1` schaltet es ab (altes Verhalten). Die Ausgabe zeigt weiter „Kopieren … ms“.

**Schnellere Shader (nebel, feuer, tiefe):** Diese drei brauchten auf dem Pi 3B+ 10 bis 14 ms zum Zeichnen. Jetzt rechnen sie mit weniger Rausch-Stufen, das Rauschen kommt aus einer 256x256-Textur (ein Zugriff statt 8 Hash-Berechnungen), `tiefe` hat weniger Schritte und Iterationen. Die alten Versionen bleiben zum Vergleichen als `nebel-original`, `feuer-original`, `tiefe-original` (nicht im `--shader all`). Zeiten messen auf dem Pi (ohne `sudo`): `./pi_cube --bench --gl --six` tastet 200 Zeitpunkte von 0 bis 40 s ab und zeigt Mittel, Maximum und die Zeit des Maximums je Shader (so sind auch die Phasen der Logo-Show dabei). Zum Trennen der Wirkung: `PI_CUBE_NOISE=hash ./pi_cube --bench --gl --six` rechnet die neuen Shader mit dem alten Hash-Rauschen statt der Textur.

**Webseite:** Sie merkt selbst, wenn `pi_cube` neu gestartet wurde und sich die Animationsliste geaendert hat (der Status enthaelt eine Kennung der Liste), und baut die Knoepfe neu auf. Ein Neuladen der Seite ist nach einem Update nicht mehr noetig.

**Matrix-Zeichen (`--gl --shader matrix`):** Wie im Film regnen gespiegelte halbbreite Katakana, Ziffern und ein paar Symbole in gruenen Spalten, vorne ein helles Zeichen, dahinter ein Schweif, der ausblendet; die Zeichen wechseln von selbst. Es wird entlang der Schwerkraft auf die Ecke projiziert, die Spalten laufen von oben gesehen senkrecht ueber alle drei oberen Flaechen und setzen sich auf den unteren (gespiegelt, dunkler) fort. Die 64 Zeichen stecken als Atlas (8 x 8 Zeichen zu 12 x 16 Pixeln) in `glyph_data.h`, erzeugt von `tools/make_glyph_atlas.py` (Pillow und eine Schrift mit halbbreiten Katakana, hier Noto Sans CJK JP Bold, SIL Open Font License; anderer Zeichensatz: Skript anpassen, `python3 tools/make_glyph_atlas.py > glyph_data.h`). Zeichengroesse (`CWID`, `CHGT`), Tempo, Schweiflaenge und Farbe stehen im Shader `matrix` in `gl_cube.cpp`. Der aeltere `regen` (Pixelstreifen entlang der Flaechendiagonalen, ohne OpenGL) bleibt unveraendert. Vorschau am PC: `./gl_test --view out.ppm matrix SEKUNDE`.

## Was dieses Programm noch nicht kann
- WLAN/Hotspot: siehe Abschnitt 7b (noch nicht auf dem Pi erprobt)
- IMU nur optional (`--imu`, MPU6050, siehe Abschnitt "IMU"); ohne ihn wird die Bewegung simuliert. Keine Tasten
- Digitaluhr und Ringuhr (seit 1.16) laufen mit der Systemzeit des Pi (Ortszeit, Zeitzone mit `timedatectl` pruefen; ohne Netz stimmt die Zeit nur, wenn eine Uhr-Batterie/NTP sie liefert). Messwerte, Stadion und Zufallsmodus brauchen Daten bzw. andere Animationen und fehlen in der Liste
- Vom ESP uebernommen: zufallsfarben, regen, sand, feuer, feuerwerk, muster, physarum, lenia, kuramoto, korallen, blitze, wasser, murmeln, schlange, schwarm. Noch nicht dabei: musik, energie (brauchen Mikrofon bzw. Daten), uhr, wetter, messwerte, stadion, zufall.
- Ohne IMU laeuft wie beim ESP eine simulierte Bewegung (kippen, ab und zu schuetteln), damit wasser, murmeln, blitze, schwarm und Co. leben. `--no-sim` schaltet sie ab (feste Lage). Die OpenGL-Shader bekommen immer die feste Lage.
- Farben koennen anders aussehen als auf dem ESP: die Bibliothek wendet eine eigene Helligkeitskurve an

## IMU (MPU6050 / GY-521): echtes Kippen und Schuetteln

**IMU-Schalter auf der Webseite (seit 24.12.):** Ist ein Sensor angeschlossen (`--imu`), erscheint auf der Handy-Seite die Karte "Lagesensor (IMU)" mit einem Knopf zum Ein-/Ausschalten. Aus = der Sensor wird ignoriert, der Wuerfel steht in der Ruhelage auf der Ecke (kein Kippen, kein Schuetteln; die simulierte Bewegung gibt es nur, wenn gar kein Sensor da ist). Der Zustand bleibt nach einem Neustart erhalten (Datei `imu_schalter.txt` neben dem Programm: `0` = aus, fehlt oder `1` = an). Ohne `--imu` wird die Karte nicht gezeigt; wurde der Sensor beim Start nicht gefunden, steht dort "nicht gefunden" (ohne Knopf), liefert er gerade keine Werte "an, keine Werte". Aufruf ohne Webseite: `/api/set?imu=0` bzw. `imu=1`.

Ohne Sensor laeuft eine simulierte Bewegung. Mit einem MPU6050 (Platine GY-521, ca. 6 Euro) bekommen die CPU-Animationen (wasser, murmeln, sand, schwarm, blitze ...) die echte Schwerkraftrichtung und Schuettelstaerke; die OpenGL-Shader mit `--imu-gl` (steht seit 23.12. in den Standardoptionen des Dienstes; `nebel`, `feuer`, `lava`, `tunnel`, `seifenblase`, `galaxie`, `kern` und weitere folgen dann der echten Schwerkraft). Die Lage wird fuer die Shader zusaetzlich geglaettet (`--imu-gl-smooth S`, Standard 0,8 s), weil sie sonst sehr unruhig wirkt; die Schuettelstaerke geht abgeschwaecht (halber Wert) und weich eingeblendet (ca. 0,6 s) an die Shader. Die Richtung beim Schuetteln einzufrieren war ein Fehler (23.12.): schon Bewegen von Hand setzt shake hoch, dann reagierten die Shader nicht mehr auf das Kippen. `logo` und `matrix` behalten auch mit `--imu-gl` die feste Lage, sonst wuerde das Zeichen beim Kippen und Schuetteln mitwandern.

**Anschluss** (nur 3,3 V, nicht 5 V): VCC an Pin 1, GND an Pin 9, SDA an GPIO 0 (Pin 27), SCL an GPIO 1 (Pin 28). AD0 und INT bleiben frei (Adresse 0x68, mit AD0 an 3,3 V ist es 0x69, dann `--imu-addr 0x69`). GPIO 0/1 sind der I2C-Bus 0, denn der Bus 1 (GPIO 2/3) gehoert mit dem Triple Bonnet zu Kette 3 (siehe PINS.md; ob das Bonnet GPIO 0/1 belegt, mit dem Bonnet in der Hand pruefen).

**Pi vorbereiten:** in `/boot/firmware/config.txt` die Zeile `dtparam=i2c_vc=on` ergaenzen, neu starten. Dann sollte es `/dev/i2c-0` geben; mit `sudo apt install i2c-tools` zeigt `i2cdetect -y 0` die Adresse 68. Den Sensor fest im Wuerfel einbauen (nahe der Mitte, nicht auf einem schwingenden Teil). Wie er verdreht liegt, ist egal.

**Kalibrieren** (einmal, Dienst vorher stoppen: `sudo systemctl stop cube`): `sudo ./pi_cube --imu-calibrate`. Das Programm fragt zwei ruhige Lagen ab: (1) Wuerfel auf die Ecke stellen wie im Betrieb, (2) Wuerfel so auf den Tisch legen, dass das Panel `upper[0]` (aus `pi_layout.h`, aktuell C) nach oben zeigt. Es berechnet die Drehung Sensor -> Wuerfel und speichert sie als `imu_kalibrierung.txt` neben `pi_cube`. Stimmt der Winkel zwischen den beiden Lagen nicht (ca. 54,7 Grad), wird abgelehnt.

**Pruefen** (der Dienst muss dabei gestoppt sein, `sudo systemctl stop cube`, danach `start`; zwei Programme am selben Sensor liefern Unsinn, gemessen am 23.12.: x = -3,5 g und shake 1,00 in Ruhe): `sudo ./pi_cube --imu-test` zeigt 15 s lang 5 Zeilen pro Sekunde Rohwerte, `down` im Wuerfelsystem und `shake`. Auf der Ecke muss `down` etwa -0.58 -0.58 -0.58 sein, Betrag 1.0, shake 0. `down` wird auf Laenge 1 normiert; der Rohwert-Betrag darf in Ruhe je nach Lage zwischen ca. 0,9 und 1,05 liegen (Nullpunkt-/Skalenfehler des MPU6050, gemessen am 23.12.: 0,92 bis 1,05), das stoert weder Richtung noch Schuetteln (Totzone 0,25 g). Beim Bewegen des Sensors steigt shake; im Stillstand bleibt er bei 0. Beim Schuetteln steigt shake Richtung 1.

**Betrieb:** `--imu` steht seit 23.12. in den Standardoptionen von `install_service.sh`; bei einem Dienst, der aelter ist, in `/etc/systemd/system/cube.service` ergaenzen (danach `sudo systemctl daemon-reload && sudo systemctl restart cube`). Bus oder Adresse: `--imu-bus N`, `--imu-addr 0x69`. Antwortet der Sensor nicht, laeuft das Programm mit der simulierten Bewegung weiter und sagt es; faellt er spaeter aus, ebenso. Der Lesethread misst 100 Mal pro Sekunde (Bereich +-4 g, Tiefpass ca. 44 Hz) auf den Kernen 0 bis 2.

**Diagnose:** `--imu-debug` gibt alle 2 s eine Zeile aus: Anzahl Messungen, Lesefehler, Ausreisser ("spitzen", Werte weit neben dem Median der letzten drei), kleinster/groesster Betrag |a|, groesster shake-Wert, kleinster/groesster Abstand der Messungen und die Lage, die die Shader bekommen. Bei ruhigem Sensor: fehler=0, spitzen=0, |a| nur in einem engen Bereich, shake max 0.00, dt um 10 ms. Die Messwerte laufen vor dem Filter durch einen Median ueber drei Werte je Achse (Ausreisser kommen nicht durch, kostet 10 ms Verzoegerung).

**Technik:** `imu.h` (Rechnung ohne Hardware testbar, `test_imu.cpp`): Kalibrierung nach dem TRIAD-Verfahren aus den zwei Lagen, Lage = Tiefpass (ca. 0,1 s) der gedrehten Beschleunigung, Schuetteln = Abweichung des Betrags von 1 g (ruhiges Kippen aendert den Betrag nicht): unter 0,25 g Rauschen, ab 1,2 g voll, schneller Anstieg, Abklingen in ca. 1,2 s. Schwellen stehen in `Filter::step`. Die Kennung des Chips (0x68, 0x70, 0x71, 0x73) wird gelesen; andere werden mit Hinweis trotzdem versucht. Ohne Hardware testen: `--imu-bus -1` liest die Messwerte aus `/tmp/imu_fake.txt` ("x y z" in g).

## Dateien
`pi_cube.cpp` Hauptprogramm, `pi_test.*` Testmuster zur Inbetriebnahme, `test_pattern.cpp` Test, `pi_web.*` Webserver, `web_page.h` Handy-Seite, `test_web.cpp` Test, `install_service.sh` Autostart, `cube-update.sh` Firmware-Update, `make_firmware.sh` Firmware-Zip mit Pruefliste, `test_update.sh` Test der Pruefung (`fw_page.h` Webseite, `anim/fwstatus.*` Statusdatei, `anim/fwprogress.*` Anzeige auf dem Wuerfel, `test_fw.cpp` Test), `anim/version.*` Versionsnummer, `anim/alarm.*` `anim/timerviz.*` `anim/alarmweb.*` Timer, Wecker, Sanduhr (`test_alarm.cpp`), `cube-net.sh` + `install_net.sh` WLAN/Hotspot, `gl_cube.*` OpenGL-Renderer und Shader, `gl_geo.*` 3D-Lage der Panel-Blocke, `glyph_data.h` Zeichenatlas (`tools/make_glyph_atlas.py`), `gl_test.cpp`/`test_geo.cpp` GL-Tests, `pi_map.h` Abbildung Bild -> Leinwand, `copy_pool.h` Kopier-Threads, `imu.h` Lagesensor (`test_imu.cpp`), `test_copy.cpp` Test, `pi_layout.h` Panelanordnung, `test_map.cpp` Test, `anim/` Animationscode,
`PINS.md` Verdrahtung, `Makefile`.


## Logo

Ordner `logo/`: Logo (LED-Wuerfel auf der Ecke mit Punktschrift-Wortmarke, Arbeitstitel "CubePi75") als SVG und PNG, dazu Launcher-Icon
und Favicon. `python3 logo/make_logo.py` erzeugt alles aus einer gemeinsamen Geometrie neu, schreibt `web_logo.h` (Routen `/logo.svg` und
`/favicon.svg` der Weboberflaeche) und die Android-Vektoren in `logo/android/`. Den Namen aendert man in `WORD` im Skript (Glyphen: 5x7-Punktschrift).

### Start-Animation (`startlogo`, seit 25.12.)
Beim Start laeuft zuerst die Start-Animation, danach das WLAN-Symbol (`--net-status`), danach die letzte Animation: Der Logo-Wuerfel (isometrischer LED-Wuerfel mit 8x8 Punkten je Flaeche) baut sich von der vorderen Ecke aus auf, dann erscheinen nacheinander die Woerter "Cube" und "Pi75" in Punktschrift. Ablauf 10,8 s (Logo 3,8 s, "Cube" 2,1 s, "Pi75" 2,0 s, zuletzt die Firmware-Version "V1.0" 2,3 s, `anim/version.cpp`), auf allen sechs Flaechen aufrecht lesbar. Ein Befehl der Webseite beendet sie sofort; `--no-startlogo` schaltet sie ab; ohne `--test` immer aktiv. Ausserdem als normale Animation `startlogo` in der Liste (laeuft dort in Schleife). Die Punkte, Helligkeiten und Buchstaben kommen aus `anim/startlogo_data.h`, erzeugt von `logo/make_logo.py` (derselbe Entwurf wie Webseite und App). Code: `anim/startlogo.cpp`, Test: `test_startlogo`.
