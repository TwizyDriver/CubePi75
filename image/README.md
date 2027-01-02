# CubePi75 als fertiges SD-Karten-Image

Das Image ist **Raspberry Pi OS Lite (64 bit)** mit der kompletten Wuerfel-Software: Anzeige-Bibliothek und Programm sind schon gebaut, die Dienste `cube` (Anzeige, Webseite, App-Schnittstelle) und `cube-net` (WLAN oder eigener Hotspot) laufen beim Einschalten von selbst. Es gibt keine Skripte auszufuehren.

**Mindestens:** Raspberry Pi 3B+ (ein 3B ohne Plus ist nicht getestet), SD-Karte mit **8 GB** oder mehr, sechs HUB75-Panels wie in [PINS.md](../pi/PINS.md) verdrahtet.

## Installieren

1. Unter [Releases](https://github.com/TwizyDriver/CubePi75/releases) die Datei `CubePi75-Image-X.Y.img.xz` laden (nicht entpacken).
2. Mit dem [Raspberry Pi Imager](https://www.raspberrypi.com/software/) auf die SD-Karte schreiben: **Betriebssystem waehlen → Eigenes Image verwenden** (ganz unten) → die Datei waehlen → Speicher waehlen → Schreiben.
   Frage nach **Einstellungen / Anpassung: "Nein"**. Benutzer, Rechnername und WLAN bringt das Image selbst mit; die Anpassung des Imagers wuerde dazwischenfunken.
3. SD-Karte in den Pi, einschalten. Der **erste Start dauert laenger** (das Dateisystem waechst auf die ganze Karte, einige Minuten).

## Ersteinrichtung: WLAN

Der Wuerfel zeigt beim Start ein WLAN-Symbol auf allen Flaechen (weissblau = Suche, gruen = verbunden, orange durchgestrichen = kein WLAN, Hotspot laeuft).

- Ohne bekanntes WLAN macht er einen **Hotspot "Cube75"** auf. Das **Passwort** steht nach dem ersten Start in der Datei `CUBE-HOTSPOT.txt` auf der SD-Karte (Laufwerk `bootfs`, am PC lesbar; der Pi muss dafuer einmal gestartet gewesen sein).
- Handy mit dem Hotspot verbinden, im Browser **http://10.42.0.1/wlan** oeffnen, das Heim-WLAN waehlen und das Passwort eingeben. Danach erreichst du den Wuerfel unter **http://Cube75.local** (oder ueber die App).
- Die Webseite und die Android-App funktionieren wie in der [Hauptanleitung](../pi/README.md) beschrieben.

### Alles vorab festlegen (optional)

Vor dem ersten Start eine Textdatei **`cube-config.txt`** auf die Boot-Partition der SD-Karte legen (Laufwerk `bootfs`). Sie wird einmal gelesen und danach geloescht:

```
hotspot_name=Cube75
hotspot_passwort=mindestens8zeichen
wlan_land=DE
# nur wenn du per SSH arbeiten willst:
ssh_passwort=dein-kennwort
```

- `hotspot_passwort`: 8 bis 63 Zeichen. Fehlt es, wird ein Zufallspasswort erzeugt (siehe oben).
- `wlan_land`: Zwei-Buchstaben-Code, Standard `DE`.
- `ssh_passwort`: setzt das Kennwort fuer den Benutzer `cube75` und schaltet SSH ein. Ohne diese Zeile ist SSH aus und der Benutzer gesperrt (kein Standardkennwort im Image). Alternativ schaltet eine leere Datei namens `ssh` auf der Boot-Partition SSH ein, die Anmeldung geht dann nur mit einem SSH-Schluessel.

## Was im Image ist

- Benutzer `cube75`, Rechnername `Cube75`, Zeitzone Europe/Berlin, WLAN-Land DE; kein Standardkennwort.
- Die Software liegt in `/home/cube75/pitest` (gebaut), die Anzeige-Bibliothek in `/home/cube75/rpi-rgb-led-matrix`. Firmware-Updates ueber die Webseite oder die App bauen dort wie gewohnt auf dem Pi.
- Einstellungen aus Abschnitt 1 der Hauptanleitung sind schon gesetzt: Tonausgabe aus, `isolcpus=3`, serielle Konsole aus, Bluetooth an, Lagesensor-Bus (`i2c_vc`), OpenGL-Treiber (`vc4-kms-v3d`), Swap und cloud-init aus.
- Bluetooth-Controller koppelst du auf der Webseite unter `/controller`.

## Was (noch) nicht geprueft ist

- Das Image-Bauen ist **nicht auf einem echten Pi getestet**. Die Bauskripte wurden nur auf Syntax und den Erststart-Teil geprueft. Der erste Lauf braucht vermutlich Nachbesserungen; bitte Fehler melden.
- Ob das Image auf dem Pi 3B+ sauber bootet, das Panelbild ohne Flackern kommt und die Ersteinrichtung wie oben klappt, zeigt erst ein Test auf echter Hardware.
- Die Basis ist jeweils das aktuelle "Raspberry Pi OS Lite (64 bit)" zum Zeitpunkt des Baus (Name steht in der Zusammenfassung des Laufs). Aendert Raspberry Pi den Aufbau, kann der Bau brechen.

## Fuer Entwickler: wie das Image gebaut wird

Ein GitHub-Workflow (`.github/workflows/image.yml`) laeuft auf einem kostenlosen arm64-Runner, ohne Emulation:

1. Tests der Software (`make test GL=0`).
2. Aktuelles Raspberry Pi OS Lite (64 bit) laden, SHA256 pruefen.
3. `image/build-image.sh`: Image vergroessern, einhaengen, `pi/` hineinkopieren, per `chroot` `image/provision.sh` ausfuehren (Pakete, Bibliothek, Bauen, Dienste, Systemeinstellungen), freien Platz nullen, mit `xz` packen.
4. Als Artefakt speichern; bei einem veroeffentlichten Release zusaetzlich an das Release haengen.

Von Hand starten: Reiter **Actions → Image bauen → Run workflow**. Das fertige Image liegt dann als Artefakt am Lauf (7 Tage). `image/cube-firstboot.sh` ist der Erststart-Dienst (Hotspot-Passwort, `cube-config.txt`).

Lizenz: Die Software steht unter GPL 2.0 (siehe `LICENSE`), ebenso `rpi-rgb-led-matrix`. Das Image enthaelt zusaetzlich Raspberry Pi OS (Debian) mit den jeweiligen Lizenzen der Pakete.
