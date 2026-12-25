#!/bin/bash
# Packt die Software des Wuerfels als Firmware-Zip mit Pruefliste (FIRMWARE.manifest).
# Nur so erstellte Zips nimmt cube-update.sh (Upload ueber Webseite/App) an.
#
#   ./make_firmware.sh [ausgabe.zip]        Standard: ../CubePi75-Firmware-<Version>.zip
#
# Die Version steht in anim/version.cpp (kVersion). Die Pruefliste enthaelt Produktname, Version und die SHA256-Summe jeder Datei;
# der Pi prueft sie vor dem Bauen. Aufgenommen werden nur Quelltext, Skripte, Bilder und Doku (keine Programme, keine Einstellungen).
set -eu
cd "$(dirname "${BASH_SOURCE[0]}")"
TOP=$(basename "$PWD")
VER=$(grep -o 'kVersion = "[^"]*"' anim/version.cpp | head -1 | cut -d'"' -f2)
printf '%s' "$VER" | grep -qE '^[0-9][0-9.]{0,3}$' || { echo "Ungueltige Version '$VER' in anim/version.cpp" >&2; exit 1; }
OUT=${1:-"$PWD/../CubePi75-Firmware-$VER.zip"}
case "$OUT" in /*) ;; *) OUT="$(pwd -P)/$OUT" ;; esac

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
find . -type f \( -name Makefile -o -name '*.cpp' -o -name '*.h' -o -name '*.sh' -o -name '*.md' -o -name '*.png' -o -name '*.py' \
  -o -name '*.xml' -o -name '*.svg' -o -name '*.patch' -o -name '*.bat' \) \
  ! -path './obj/*' ! -path './bilder/*' ! -path '*/__pycache__/*' ! -name FIRMWARE.manifest -print \
  | sed 's#^\./##' | LC_ALL=C sort >"$TMP/files"
if grep -qvE '^[A-Za-z0-9._/-]+$' "$TMP/files"; then
  echo "Dateinamen mit Sonderzeichen/Leerzeichen:" >&2; grep -vE '^[A-Za-z0-9._/-]+$' "$TMP/files" >&2; exit 1
fi
for need in Makefile pi_cube.cpp anim/anim.cpp cube-update.sh anim/version.cpp; do
  grep -qxF "$need" "$TMP/files" || { echo "Fehlt: $need" >&2; exit 1; }
done

{
  echo "CubePi75-Firmware 1"
  echo "product CubePi75"
  echo "version $VER"
  xargs -d '\n' sha256sum <"$TMP/files"
} >"$TMP/manifest"
cp "$TMP/manifest" FIRMWARE.manifest

rm -f "$OUT"
(cd .. && { sed "s#^#$TOP/#" "$TMP/files"; echo "$TOP/FIRMWARE.manifest"; } | zip -q -X "$OUT" -@)
echo "Firmware $VER: $(wc -l <"$TMP/files") Dateien, $(du -k "$OUT" | cut -f1) KB -> $OUT"
