# Verdrahtung Raspberry Pi 3B -> HUB75 (Pinbelegung "regular" der Bibliothek)

Quelle: `lib/hardware-mapping.c` der Bibliothek hzeller/rpi-rgb-led-matrix (Stand 13.12.2026), Abschnitt `"regular"`.
Die Nummern des Pi-Steckers sind die normale Zuordnung GPIO (BCM) -> Pin des 40-poligen Steckers.

## Ein Panel (Kette 1), direkt mit Steckkabeln

| Signal    | GPIO (BCM) | Pi-Steckerpin | HUB75-Pin am Panel |
|-----------|-----------:|--------------:|-------------------:|
| R1        | 11         | 23            | 1                  |
| G1        | 27         | 13            | 2                  |
| B1        | 7          | 26            | 3                  |
| R2        | 8          | 24            | 5                  |
| G2        | 9          | 21            | 6                  |
| B2        | 10         | 19            | 7                  |
| E         | 15         | 10            | 8                  |
| A         | 22         | 15            | 9                  |
| B         | 23         | 16            | 10                 |
| C         | 24         | 18            | 11                 |
| D         | 25         | 22            | 12                 |
| CLK       | 17         | 11            | 13                 |
| LAT       | 4          | 7             | 14                 |
| OE        | 18         | 12            | 15                 |
| GND       | -          | 6 (auch 9, 14, 20, 25) | 4 und 16  |

- Die HUB75-Pinnummern sind die uebliche Reihenfolge des 2x8-Steckers (R1 G1 / B1 GND / R2 G2 / B2 E / A B / C D / CLK LAT / OE GND).
  **Pruefe sie gegen die Beschriftung deines Panels.** Bei 64 Zeilen sitzt E auf Pin 8 (bei kleineren Panels ist das ein GND-Pin).
  Dein ESP-Aufbau nutzt dieselben Signale, du kannst die Zuordnung auch von dort uebernehmen.
- Das Panel bekommt **5 V aus dem eigenen Netzteil**. Die Massen von Netzteil, Panel und Pi muessen verbunden sein.
  Den Pi nicht ueber das Panel-Netzteil speisen, solange du das nicht bewusst so baust.
- Kabel kurz halten (unter 20 cm), wenn moeglich neben jedes Signal eine Masse legen.
- **Panel A** (mit den neuen AHCT245) ist das richtige Testpanel: Seine Eingangspuffer erwarten nur 2 V fuer "high", die 3,3 V des Pi reichen. Die
  Originalpuffer der anderen Panels (74HC245) vertragen 3,3 V schlecht, das zeigt sich als zufaellige Pixel oder Farbsaeume.

## Funktionen, die diese Pins sonst belegen (am Pi abschalten)

| GPIO       | sonst            | noetig |
|------------|------------------|--------|
| 7, 8, 9, 10, 11 | SPI0        | SPI abgeschaltet lassen (`dtparam=spi=off`, Standard) |
| 15 (E)     | UART RxD         | serielle Konsole aus (`raspi-config` -> Schnittstellen -> Seriell -> Login-Shell: Nein) |
| 18 (OE)    | PWM / Audio      | Onboard-Sound aus (siehe README) |

## Sechs Panels mit dem Adafruit Triple Bonnet (`--six`)

Das Triple Bonnet benutzt genau die Belegung "regular" dieser Tabelle, hat drei HUB75-Ausgaenge und Pegelwandler (74AHCT245). Kein Loeten, keine Steckkabel:
IDC-Kabel von Port 1/2/3 zum jeweils ersten Panel, das zweite Panel einer Kette haengt am Ausgang des ersten. Die Panels bekommen ihren Strom getrennt (5 V, gemeinsame Masse),
das Bonnet speist keine Panels. Starte mit `--led-gpio-mapping=regular` (in `pi_cube` schon Standard). Der Schalter am Bonnet legt die E-Adresse auf Pad 4 oder 8.
GPIO 14, 2 und 3 gehoeren jetzt zu Kette 3 (serielle Konsole aus; I2C-Bus 1 steht nicht mehr zur Verfuegung, eine IMU (MPU6050) haengt an GPIO 0/1 = I2C-Bus 0, siehe README, Abschnitt IMU).

## Zur Orientierung: zwei oder drei parallele Ketten bei Handverdrahtung (`--six-2x3`)

Kette 2 bekommt eigene Datenleitungen, Adress- und Steuerleitungen (A-E, CLK, LAT, OE) gehen an beide Ketten.

| Signal Kette 2 | GPIO | Pi-Steckerpin |
|----------------|-----:|--------------:|
| R1 | 12 | 32 |
| G1 | 5  | 29 |
| B1 | 6  | 31 |
| R2 | 19 | 35 |
| G2 | 13 | 33 |
| B2 | 20 | 38 |

Pro Kette liegen drei Panels hintereinander (Ausgang des einen an den Eingang des naechsten). Das erste Panel jeder Kette zeigt Block 0
bzw. 3 des Bildes, siehe `pi_map.h` und `pi_layout.h`. Kette 3 (nur mit dem Triple Bonnet, `--six`): GPIO 14, 2, 3, 26, 16, 21 fuer R1 G1 B1 R2 G2 B2.
Fuer mehrere Panels empfiehlt die Bibliothek ein Adapterboard mit Pegelwandlern statt Steckkabeln.
