# CubePi75-App (Android)

Fernbedienung für CubePi75, den LED-Würfel. Sie spricht dieselbe Schnittstelle wie die Webseite des Pi.

**Funktionen**
- Findet CubePi75 selbst im WLAN (probiert die gespeicherte Adresse, 192.168.178.59, Cube75.local, 10.42.0.1 und dann alle Adressen des Handy-Netzes). Von Hand eintragbar.
- Liste aller Animationen und GL-Shader mit Suchfeld, Antippen = starten, Zurück/Weiter
- Helligkeit, automatischer Wechsel (Aus, 10 s, 30 s, 1 min, 5 min)
- Schalter für den Lagesensor (IMU)
- Ton vom Handy an CubePi75 senden (UDP, Port 9876): entweder der Ton, der gerade auf dem Handy läuft (Spotify, YouTube …), oder das Mikrofon

Nicht getestet: Der Code wurde ohne Android-SDK geschrieben und nie gebaut oder gestartet. Falls der Build Fehler meldet, die Meldung an Claude schicken.

## 1. Android Studio installieren (einmalig, am PC)
1. https://developer.android.com/studio → Android Studio herunterladen und installieren (alle Vorgaben beibehalten, es bringt Java und das Android-SDK mit).
2. Beim ersten Start den Einrichtungsassistenten durchlaufen lassen (lädt das SDK, einige GB).

## 2. Projekt öffnen und APK bauen
1. Die Zip `WuerfelApp.zip` entpacken, zum Beispiel nach `C:\WuerfelApp`.
2. Android Studio: **Open** → den Ordner `WuerfelApp` wählen → "Trust Project".
3. Warten, bis unten die Synchronisierung ("Gradle sync") fertig ist. Fragt Android Studio nach dem Nachladen von "Android SDK Platform 34" oder einem Update des Gradle-Plugins: Installieren bzw. "Update" bestätigen.
4. Menü **Build → Build Bundle(s) / APK(s) → Build APK(s)**.
5. Unten erscheint "APK(s) generated successfully" → **locate**. Die Datei heißt `app-debug.apk` (Ordner `app\build\outputs\apk\debug`).

## 3. APK aufs Handy
1. `app-debug.apk` aufs Handy kopieren (USB-Kabel, Google Drive oder per Mail an dich selbst).
2. Auf dem Handy die Datei antippen. Android fragt nach "Installation aus unbekannten Quellen": für die App, mit der du die Datei öffnest (z. B. Dateien oder Chrome), erlauben, dann installieren.
3. App "CubePi75" öffnen. Handy muss im selben WLAN wie der Pi sein.

## Ton vom Handy
- Am Pi muss der Dienst mit `--audio-udp 9876` laufen (ist bei dir schon so).
- In der App den Schalter "Ton an CubePi75 senden" einschalten. Beim ersten Mal fragt Android nach Mikrofon und Benachrichtigungen (nötig, damit Android die Tonaufnahme erlaubt) und dann nach der Bildschirmaufnahme: Diese Freigabe ist nur der Weg, den Ton abzugreifen, es wird **kein Bild** aufgenommen, nur Ton.
- Apps, die das Mitschneiden ihres Tons sperren (z. B. manche Streaming-Dienste mit DRM), liefern Stille. Dann "Mikrofon statt Handy-Ton" nehmen.
- Handy-Ton geht ab Android 10. Beenden: Schalter aus oder "Stopp" in der Benachrichtigung.
- Der Ton am Handy bleibt hörbar. Wenn das Handy stumm ist, kommt je nach Gerät auch bei CubePi75 nichts an.

## Aufbau (falls du etwas ändern willst)
- `app/src/main/java/de/daniel/wuerfel/MainActivity.kt`: Oberfläche, Suche, Steuerung
- `.../AudioService.kt`: Tonaufnahme und UDP-Versand (Paket "AUD1" + 320 Samples, 16 kHz mono, alle 20 ms, wie `tools/cube_audio.py`)
- Schnittstelle des Pi: `/api/state`, `/api/list`, `/api/set?anim=..&next=1&prev=1&bright=..&auto=..&imu=..&audio=..`

## Bedienung ab Version 1.3

- Hauptseite: oben die Karte "Läuft gerade" mit Zurück/Weiter, Helligkeit und automatischem Wechsel, darunter der Musik-Schalter, darunter die Animationen als Kacheln.
- Kategorien und Favoriten: oben in der Kachelliste wählen. Eine Kachel lange drücken, um sie als Favorit zu merken oder wieder zu entfernen. Die Favoriten werden nur auf dem Handy gespeichert.
- Das Zahnrad oben rechts öffnet die Einstellungen: Verbindung und Suche, Lagesensor, Mikrofon-Modus, Test- und Kalibriermuster, Version.
- Neue Animationen auf CubePi75 erscheinen ohne Schönnamen unter "Weitere". Namen und Kategorien stehen im Quelltext in `MainActivity.kt` (`catalog`, `shaderTitles`).

## Eigene Bilder (ab Version 1.4)

- Auf der Hauptseite erscheint die Karte "Eigene Bilder" (nur, wenn die Software auf CubePi75 aktuell ist). "Galerie öffnen" zeigt alle gespeicherten Bilder.
- Oben in der Galerie wählst du vor dem Hochladen die Darstellung und die Anpassung, optional einen Namen, dann "Bild oder GIF hinzufügen". Mehrere Bilder auf einmal gehen auch; dann gilt der Dateiname als Name.
- Ein Bild antippen zeigt es auf CubePi75. Darunter lassen sich Darstellung (Standard, Vertex, Flat, Horizon) und Anpassung (Füllen, Einpassen) später ändern, außerdem Umbenennen und Löschen.
- Darstellungen: Rundum läuft rundherum über den ganzen Cube, Um die Ecke wickelt das Bild um eine Ecke, Jede Seite zeigt das ganze Bild auf jeder Fläche, Aufrecht bleibt an der Schwerkraft ausgerichtet (braucht den Lagesensor).
- Farbe (ab Version 1.5): Original, Invertiert, Schwarzweiß oder Einfarbig (das Bild wird in einer Farbe deiner Wahl gezeigt, die Helligkeit bleibt). Das lässt sich auch später für jedes Bild ändern.
- Bewegung (ab Version 1.12): Keine, Drehen, Wippen, Staub, Explosion, Wirbel, Glitch, Wellen, Pulsieren, Glanz oder Zufall. Staub, Explosion, Wirbel und Glitch lassen das Bild nach ein paar Sekunden zerfallen und wieder aufbauen, die anderen laufen ununterbrochen. Auch das lässt sich später für jedes Bild ändern (braucht Firmware 1.14).
- Fotos werden auf dem Handy auf höchstens 256 Pixel verkleinert. GIFs gehen unverändert an CubePi75 (bis 12 MB) und laufen mit ihren Bilddauern.
- Die Bilder liegen auf dem Pi im Ordner `~/pitest/bilder/` und sind auch über die Webseite von CubePi75 erreichbar.

## Updates von GitHub (ab Version 1.14)

- Neue Firmware und neue App-Versionen liegen als Dateien in einem Release auf GitHub (TwizyDriver/CubePi75). Die App schaut beim Start und beim Zurückkehren in die App nach (höchstens alle 30 Minuten) und zeigt oben auf der Hauptseite eine Karte, wenn etwas Neueres da ist.
- Neue Firmware: "Auf CubePi75 installieren" lädt `CubePi75-Firmware-X.Y.zip` von GitHub aufs Handy und schickt sie an CubePi75. Der Fortschritt steht unter Einstellungen, "Firmware von CubePi75". Dafür muss das Handy im Heim-WLAN mit Internet sein, nicht im Hotspot von CubePi75.
- Neue App: "App herunterladen" öffnet die APK im Browser; danach installiert Android sie (beim ersten Mal die Installation aus dieser Quelle erlauben). Die APK muss mit demselben Schlüssel signiert sein wie die installierte App, sonst lehnt Android das Update ab.
- Unter Einstellungen, "Firmware von CubePi75" gibt es zusätzlich "Auf GitHub nach Updates suchen" mit einer Anzeige, was gefunden wurde.
- Dateinamen im Release: `CubePi75-Firmware-1.17.zip` (Firmware) und `CubePi75-1.14.apk` (App). Die Version im Namen entscheidet. Nur veröffentlichte Releases zählen, keine Entwürfe und keine Vorab-Versionen.

## Uhr und Wetter (ab Version 1.13, braucht Firmware 1.17)

- Auf der Hauptseite erscheint die Karte "Uhr und Wetter". Sie öffnet die Einstellungen für die Animationen "Digitaluhr" und "Wetter".
- Das Wetter kommt aus dem Internet (Open-Meteo), nicht von Home Assistant. CubePi75 braucht dafür WLAN mit Internet.
- Ort: Ortsname oder Postleitzahl eintippen, "Suchen" und den Treffer antippen. Der Würfel merkt sich den Ort.
- Wetterseiten: Temperatur ist immer dabei, Tief/Hoch, Regen, Wind und Morgen (Vorhersage für morgen, ab Firmware 1.25) lassen sich ein- und ausschalten. Alle Seiten zeigen jetzt ein Symbol (Wetterlage, Thermometer, Tropfen, Wind), auch die Temperaturseite der Digitaluhr. Dazu die Sekunden pro Seite und wie oft das Wetter abgerufen wird.
- Uhr: Sie wechselt zwischen Uhrzeit, Datum (mit Wochentag) und Temperatur. Wähle die Seiten, die Sekunden pro Seite und den Übergang (Überblenden, Staub, Explosion, Wirbel, Glitch oder Zufall).

## Timer, Wecker, Zeitplan und Sanduhr (ab Version 1.15, Zeitplan ab App 1.16 mit Firmware 1.22)

- Auf der Hauptseite erscheint die Karte "Timer, Wecker und Zeitplan". "Öffnen" zeigt die Seite mit Timer, Wecker, Zeitplan und Sanduhr-Einstellungen.
- Timer: eine Voreinstellung antippen (1 min bis 1 h, startet sofort als Sanduhr) oder Minuten und Sekunden eintippen und "Start als Sanduhr" oder "Start als Zahl". Der Würfel zeigt dann die Sanduhr (der Sand rieselt genau so lange wie der Timer) oder die Restzeit als Zahl. Pause, "+1 min" und Stopp stehen darunter, solange ein Timer läuft.
- Wecker: "Wecker hinzufügen", Uhrzeit antippen und die Wochentage wählen. Ohne Wochentage klingelt er einmal und schaltet sich danach aus. Bis zu 8 Wecker.
- Nachtruhe (App 1.17, Firmware 1.23): Karte "Nachtruhe" auf der Seite. "Nachtruhe ist aus" antippen zum Einschalten, dann "Würfel ausschalten um" und "Würfel wieder einschalten um" wählen. Ohne Wochentage gilt es jeden Abend. Morgens beim Einschalten lassen sich Helligkeit und Animation festlegen. Die Karte "Weitere Zeitregeln" ist für Sonderfälle.
- Zeitplan (Firmware 1.22): "Regel hinzufügen", Uhrzeit antippen, Wochentage wählen (ohne Auswahl jeden Tag). Dann "Würfel aus" (dunkel) oder "Würfel an" mit Helligkeit und Animation (oder "unverändert"). Die Regel gilt ab der Uhrzeit, auch nach einem Neustart. Beispiel: 22:00 aus, 06:30 an mit 50 % und Digitaluhr. Bedienst du den Würfel in der App, geht er sofort wieder an. Ein Wecker blinkt auch bei dunklem Würfel. Bis zu 8 Regeln.
- Klingeln: Der ganze Würfel blinkt orange und zeigt "TIMER ENDE" oder "WECKER" mit der Uhrzeit. Oben auf der Hauptseite erscheint eine Leiste mit "Quittieren" und "Schlummern 5 min". Ohne Quittieren hört es nach 5 Minuten auf. Nach dem Quittieren zeigt der Würfel wieder die vorherige Animation.
- Sanduhr: Aussehen (Bunt, Schichten, Einfarbig) und die Dauer der Vorführung, wenn die Animation "Sanduhr" ohne Timer läuft.

## WLAN einrichten (ab Version 1.6)

Beim ersten Einschalten kennt CubePi75 noch kein WLAN und macht nach ein bis zwei Minuten einen eigenen Hotspot auf. Damit lässt sich das Heim-WLAN direkt aus der App einrichten:

1. Handy mit dem Hotspot **Cube75** verbinden. Fragt Android, ob die Verbindung ohne Internet bleiben soll: **Ja**.
2. App öffnen. Sie findet CubePi75 unter 10.42.0.1 und fragt „WLAN einrichten?“. Alternativ: Einstellungen (⚙) → **WLAN von CubePi75 einrichten …**
3. Die App sucht die Netze mit dem WLAN-Empfänger des **Handys** (der Hotspot von CubePi75 bleibt an). Beim ersten Mal fragt Android nach der Standort-Erlaubnis; das braucht Android für jede WLAN-Suche, der Standort wird nicht gespeichert. Der Standort (GPS) muss am Handy eingeschaltet sein. Dein Netz antippen, Passwort eingeben, **Verbinden**. Ein verstecktes Netz: „Name selbst eingeben“. Ohne Erlaubnis sucht ersatzweise CubePi75 selbst (Hotspot dann etwa 10 Sekunden aus).
4. CubePi75 verlässt den Hotspot. Handy wieder mit dem normalen WLAN verbinden. Die App sucht CubePi75 selbst (auch unter http://Cube75.local erreichbar).

Falsches Passwort: Nach etwa einer Minute ist der Hotspot wieder da, die App zeigt „fehler …“. Gespeicherte Netze lassen sich dort auch vergessen.
Das Passwort wird nur an CubePi75 gesendet und nirgends in der App gespeichert.

## Firmware-Update (ab Version 1.8)

Die Pi-Software von CubePi75 lässt sich aus der App aktualisieren: Einstellungen (⚙) → **Firmware von CubePi75** → „Firmware-Datei wählen und installieren …“ → die Zip-Datei der Pi-Software (z. B. `pitest.zip`) wählen → bestätigen.

CubePi75 baut die Software selbst und zeigt dabei die Prozentzahl und einen Balken auf allen Seiten. Die App zeigt denselben Fortschritt (Hochladen, Prüfen, Bauen, Einsetzen, Neustart). Beim Neustart ist CubePi75 etwa 10 bis 30 Sekunden nicht erreichbar, das ist normal. Am Ende zeigt das Start-Logo die neue Version („V1.1“). Bei einem Fehler bleibt oder kommt die alte Version zurück, die App zeigt dann die Fehlermeldung.

Dasselbe geht im Browser unter `http://Cube75.local/firmware`. Die erste Version mit dieser Funktion muss einmal wie bisher von Hand auf den Pi (siehe Pi-README), danach geht alles über App oder Browser.

## Controller für die Spiele (ab Version 1.22, braucht Firmware 1.30)
- Die Spiele (Pac-Man, Schlange, Tron, Tetris, Pong, Würfeln, Zauberwürfel) werden nicht mehr durch Kippen gesteuert, sondern mit einem Bluetooth-Controller (z. B. 8BitDo SN30 Pro). Ohne Controller spielen sie von selbst.
- Auf der Hauptseite gibt es die Karte „Controller (Bluetooth)“ mit dem Knopf „Controller koppeln“. Er öffnet die Seite des Würfels im Browser des Handys; dort wird gesucht, gekoppelt und live gezeigt, welche Tasten ankommen.
- Der Lagesensor bleibt für alle anderen Animationen in Betrieb.
- Ab Version 1.23 (Firmware 1.32) gibt es in dieser Karte einen Schalter „Bluetooth am Würfel“. Aus = Bluetooth des Pi ist gesperrt (Controller getrennt, Koppeln geht nicht); der Zustand bleibt auch nach einem Neustart. Derselbe Schalter steht oben auf der Controller-Seite.
