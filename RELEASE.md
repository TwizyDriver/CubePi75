# Neue Version veröffentlichen

Die App von CubePi75 sucht auf GitHub selbst nach neuer Firmware und neuer App-Version. Dafür gilt:

1. Auf GitHub im Repository: **Releases → Draft a new release**.
2. Tag zum Beispiel `v1.17` (Name egal), Titel nach Wunsch.
3. Als Dateien anhängen (die Dateinamen sind wichtig, die Version steht im Namen):
   - `CubePi75-Firmware-X.Y.zip` – erstellt mit `./make_firmware.sh CubePi75-Firmware-X.Y.zip` im Ordner `pi/` (X.Y = `kVersion` in `pi/anim/version.cpp`).
   - `CubePi75-X.Y.apk` – die fertige App (X.Y = `versionName` in `android/app/build.gradle.kts`).
   Es müssen nicht beide in jedem Release liegen. Die App nimmt je Dateityp die höchste Version aus den letzten 20 Releases.
4. **Publish release** (kein Entwurf, kein "pre-release").

Danach zeigt die App auf dem Handy oben eine Karte "Neue Firmware" beziehungsweise "Neue App-Version", sobald die Version höher ist als die installierte.

Hinweise:
- Die APK muss immer mit demselben Schlüssel signiert sein, sonst lehnt Android das Update ab.
- Die Firmware prüft der Pi selbst (Prüfliste mit SHA256 im Zip). Sie schützt vor Übertragungsfehlern, nicht davor, dass jemand mit Zugriff auf das GitHub-Konto eine eigene Datei veröffentlicht.
- Die Abfrage nutzt die öffentliche GitHub-Schnittstelle ohne Anmeldung (60 Anfragen pro Stunde und Adresse). Das Repository muss öffentlich bleiben.

## Fertiges SD-Karten-Image

Beim Veröffentlichen eines Releases baut der Workflow `.github/workflows/image.yml` automatisch das Image `CubePi75-Image-X.Y.img.xz` (Raspberry Pi OS Lite 64 bit mit der Wuerfel-Software) und hängt es an dasselbe Release; das dauert etwa eine Stunde. Von Hand: Reiter **Actions → Image bauen → Run workflow**. Die Update-Karte der App ignoriert diese Datei (sie sucht nur `CubePi75-Firmware-X.Y.zip` und `CubePi75-X.Y.apk`). Mehr in `image/README.md`.
