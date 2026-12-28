# CubePi75

Ein LED-Würfel aus sechs HUB75-Panels (64×64 Pixel, P4), der auf einer Ecke steht, mit einem Raspberry Pi 3B+ als Steuerung. Dazu gehört eine Android-App als Fernbedienung.

Der Würfel zeigt über 100 Animationen (Natur, Weltraum, Physik, Muster, Spiele, Hologramme, Shader), reagiert auf Kippen und Schütteln (Lagesensor MPU6050), tanzt mit zwölf Musik-Animationen zur Musik vom Handy oder Windows-PC und zeigt eigene Bilder und GIFs in vier Darstellungen (Rundum, Um die Ecke, Jede Seite, Aufrecht) mit Farbeffekten.

## In English

**CubePi75** is a DIY LED cube: six 64×64 HUB75 RGB panels (P4, 24,576 LEDs) standing on a corner, driven by a **Raspberry Pi 3B+** with Henner Zeller's [rpi-rgb-led-matrix](https://github.com/hzeller/rpi-rgb-led-matrix) library. It runs 100+ animations (nature, space, physics, cellular automata, games, holograms, OpenGL ES shaders), reacts to tilt and shaking (MPU6050), dances to music streamed from a phone or PC (twelve music animations: spectrum, ring, shockwave, waterfall, liquid, warp, mandala, fireworks, bass drum, plasma, life, oscilloscope), shows your own images and GIFs, and is controlled from an **Android app** or a **web page** served by the Pi. Wi-Fi setup, firmware updates (with checksum validation) and shutdown/reboot work from the app or browser, no SSH needed.

- Gallery of all CPU animations as GIFs: [docs/GALERIE.md](docs/GALERIE.md)
- Pi software (C++17, GPL-2.0): [`pi/`](pi/), Android app (Kotlin): [`android/`](android/)
- Documentation is currently **in German** (the source code comments too); the animation names in the app and on the web page are German as well. Questions and issues in English are welcome.

## Bilder

> Die Animationen und das Modell unten sind **Computer-Renderings** (Simulation derselben Animationen, die auf dem Würfel laufen, bzw. Konstruktionsmaße). Echte Fotos des Würfels folgen und ersetzen diese Bilder.

| | | |
|---|---|---|
| ![Hologramm](docs/anim-hologramm.gif) | ![Feuer](docs/anim-feuer.gif) | ![Kaleidoskop](docs/anim-kaleidoskop.gif) |
| Hologramm (Erdkugel) | Feuer | Kaleidoskop |

**[→ Galerie aller 82 CPU-Animationen als GIF](docs/GALERIE.md)** (Computer-Rendering, Ton/Energie/Wetter aus Simulatoren)

Virtuelles Modell mit Sockel (Maße des Sockels aus der Konstruktionsdatei):

![Virtuelles Modell](docs/virtuelles-modell.png)

Bedienung per Webseite (Screenshots vom Pi-Webserver) und per Android-App:

<p>
<img src="docs/web-oberflaeche-start.png" alt="Webseite: Start" width="230">
<img src="docs/web-oberflaeche-galerie.png" alt="Webseite: Eigene Bilder" width="230">
<img src="docs/web-oberflaeche-einstellungen.png" alt="Webseite: Einstellungen" width="230">
</p>

![App-Vorschau](docs/app-vorschau.png)

*Die App-Abbildung ist ein schematischer Nachbau nach Layout und Farben der App (Texte können abweichen), kein Screenshot der echten App. Echte Screenshots folgen.*

## Technische Daten

| | |
|---|---|
| Aufbau | 6 HUB75-LED-Panels als Würfel, steht auf einer Ecke |
| Panel | 64 × 64 LEDs, P4 (4 mm Raster), 256 × 256 mm, FM6126A, 1/32 Scan |
| Kantenlänge | 256 mm |
| LEDs | 6 × 4096 = 24 576 |
| Höhe auf der Ecke | ≈ 443 mm (256 mm · √3), mit Sockel ≈ 520 mm |
| Rahmenteil (3D-Druck) | Außenmaß 259,2 × 259,2 mm, 13 mm tief, Befestigungsbohrungen im 64-mm-Raster; 6 Stück, innen mit Eckwinkeln verschraubt (Aufbau noch provisorisch, wird weiter ausgebaut) |
| Sockel (3D-Druck / Stäbe) | Platte Ø 200 mm × 5 mm mit Nabe Ø 32 mm (bis 35 mm Höhe); drei gebogene Stäbe Ø 6 mm, die oben abknicken und etwa 92 mm lang auf den drei unteren Würfelkanten liegen |
| Steuerung | Raspberry Pi 3B+ (C++17, Bibliothek hzeller/rpi-rgb-led-matrix) |
| Treiberplatine | Adafruit Triple LED Matrix Bonnet für den Raspberry Pi |
| Lagesensor | MPU6050 (optional) |
| Bedienung | Webseite auf dem Pi, Android-App, Musik vom Handy oder Windows-PC |
| Firmware | Versionsnummer im Start-Logo; Update per Webseite oder App: Zip hochladen, der Pi baut selbst (Fortschritt in % auf dem Würfel), bei Fehlern automatisch zurück auf die alte Version |

Die Gesamthöhe ergibt sich aus der Konstruktionsdatei des Sockels unter der Annahme, dass die Stabachsen auf den Würfelkanten liegen; sie ist auf wenige Millimeter genau gerechnet, nicht gemessen.

## Herkunft des Projekts

CubePi75 stammt von der Idee aus Adafruits Anleitung [RGB LED Matrix Cube for Pi](https://learn.adafruit.com/rgb-led-matrix-cube-for-pi/overview) ab: ein Würfel aus sechs 64×64-LED-Matrizen, gesteuert von einem Raspberry Pi. Gebaut ist er auf Basis des **Adafruit Triple LED Matrix Bonnet** (treibt drei Panel-Ketten parallel). Software, Animationen, Webseite und App sind eine Eigenentwicklung.

Erste Versuche mit einem ESP32-S3 verliefen nicht so erfolgreich, deshalb läuft das Projekt auf dem Raspberry Pi.

## Inhalt

| Ordner | Was drin ist |
|---|---|
| [`pi/`](pi) | Software für den Raspberry Pi (C++17): Animationen, Webseite zur Bedienung, Musik-Empfang, WLAN-/Hotspot-Einrichtung, Firmware-Update, Tests. Eigene [README](pi/README.md) mit Verdrahtung, Bauen und Inbetriebnahme. |
| [`android/`](android) | Android-App „CubePi75“ (Kotlin, ohne Fremdbibliotheken): Würfel finden, WLAN des Würfels einrichten, Animationen wählen, Helligkeit, Musik senden, eigene Bilder hochladen. Siehe [Anleitung](android/ANLEITUNG.md). |

## Schnellstart

**Pi** (Raspberry Pi OS Lite 64 Bit):

```bash
sudo apt install -y git build-essential
git clone https://github.com/hzeller/rpi-rgb-led-matrix ~/rpi-rgb-led-matrix && make -C ~/rpi-rgb-led-matrix/lib -j4
git clone https://github.com/TwizyDriver/CubePi75 ~/cubepi75
cd ~/cubepi75/pi && make -j4 && make test
```

Verdrahtung, Patch für gleichmäßige Helligkeit, Dienst und WLAN-Einrichtung stehen in [`pi/README.md`](pi/README.md).

**App:** Ordner `android/` in Android Studio öffnen, *Build → Generate App Bundles or APKs → Generate APKs*, die `app-debug.apk` aufs Handy kopieren.

## Hardware

- Raspberry Pi 3B+ mit Adafruit Triple LED Matrix Bonnet, 6× HUB75-Panel 64×64 (P4, FM6126A, 1/32 Scan), 5-V-Netzteil für die Panels
- Lagesensor MPU6050 / GY-521 (optional)
- Pinbelegung bei direkter Verdrahtung ohne Bonnet: [`pi/PINS.md`](pi/PINS.md)

## Danksagung und Lizenz

Die Ansteuerung der Panels übernimmt die Bibliothek [hzeller/rpi-rgb-led-matrix](https://github.com/hzeller/rpi-rgb-led-matrix) (GPL v2). Dieses Projekt bindet sie ein und steht deshalb ebenfalls unter der **GNU General Public License Version 2**, siehe [LICENSE](LICENSE). Der Patch `pi/patches/hzeller-row-pacing.patch` ist eine Änderung an dieser Bibliothek.

Neue Versionen veröffentlicht man als GitHub-Release, die App findet sie selbst: siehe [RELEASE.md](RELEASE.md).

Die Wetterdaten der Animation „Wetter“ und der Uhr kommen von [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0, für nicht-kommerzielle Nutzung kostenlos).

Der Stand der Software ist ein Hobbyprojekt: Es gibt keine Gewähr, und der Aufbau mit Netzteilen und LED-Panels geschieht auf eigene Verantwortung.
