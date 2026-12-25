#!/bin/bash
# Firmware-Update des Wuerfels: nimmt ein Zip der Pi-Software (wie pitest.zip), baut sie und tauscht sie gegen die laufende aus.
# Wird von pi_cube (Webseite/App, POST /api/fw/up) als eigener systemd-Dienst gestartet, damit es den Neustart von "cube" ueberlebt:
#   systemd-run --unit=cube-update --collect --no-block /bin/bash <Projektordner>/cube-update.sh <zip>
# Von Hand:   sudo ./cube-update.sh /pfad/zu/pitest.zip
#
# Ablauf (Fortschritt in /run/cube/fw_status: "PHASE PROZENT Text", siehe anim/fwstatus.h; pi_cube zeigt ihn auf dem Wuerfel):
#   check    Zip pruefen: gueltig, keine Verknuepfungen/../, nur erlaubte Dateitypen, Groesse/Platz, Pruefliste         10..15 %
#            FIRMWARE.manifest (Produkt CubePi75, Version = Programm, SHA256 jeder Datei, keine fremden Dateien)
#   build    Kopie des laufenden Ordners (samt obj/, bilder/, Einstellungen), geaenderte Dateien darueber, make   15..90 %
#   swap     Ordner tauschen (alt wird <Ordner>.old)                                                         92 %
#   restart  cube neu starten, 12 s Gesundheitspruefung; bei Fehler alten Ordner zurueck                      95 %
#   done / error
# Nur geaenderte Dateien bekommen neue Zeitstempel, also baut make nur das Noetige (ein geaenderter Header baut alles neu).
# Aendert sich das Makefile, wird komplett neu gebaut.
#
# Fuer Tests ueberschreibbar: CUBE_STATUS (Statusdatei), CUBE_SYSTEMCTL (Befehl statt systemctl), CUBE_RGB_LIB, CUBE_MAKE_ARGS, CUBE_JOBS,
# CUBE_NO_HEALTH_URL (leer = keine HTTP-Pruefung), CUBE_WORK (Ordner fuer Log und Zwischendateien).
set -u

ZIP=${1:-}
DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
PARENT=$(dirname "$DIR")
NEW="$DIR.new"
OLD="$DIR.old"
XDIR="$DIR.x"
RUNDIR=${CUBE_RUNDIR:-/run/cube}
ST=${CUBE_STATUS:-$RUNDIR/fw_status}
WORK=${CUBE_WORK:-/var/tmp/cube-fw}
LOG=$WORK/update.log
SYSTEMCTL=${CUBE_SYSTEMCTL:-systemctl}
JOBS=${CUBE_JOBS:-3}
HEALTH_URL=${CUBE_HEALTH_URL-http://127.0.0.1/api/state}
OWNER=$(stat -c %U "$DIR" 2>/dev/null || echo root)
OWNER_HOME=$(getent passwd "$OWNER" | cut -d: -f6)
RGB=${CUBE_RGB_LIB:-$OWNER_HOME/rpi-rgb-led-matrix}

mkdir -p "$WORK" "$(dirname "$ST")" 2>/dev/null
log() { printf '%s %s\n' "$(date '+%F %T')" "$*" >>"$LOG"; }
st() {  # Phase Prozent Text
  printf '%s %s %s\n' "$1" "$2" "$3" >"$ST.tmp" 2>/dev/null && mv -f "$ST.tmp" "$ST" 2>/dev/null
  log "[$1 $2%] $3"
}
HB=""
cleanup() { [ -n "$HB" ] && kill "$HB" 2>/dev/null; rm -rf "$XDIR"; }
trap cleanup EXIT
fail() {  # Meldung
  log "FEHLER: $1"
  st error 100 "$1"
  rm -rf "$NEW"
  exit 1
}

: >"$LOG.tmp"; tail -n 200 "$LOG" >>"$LOG.tmp" 2>/dev/null; mv -f "$LOG.tmp" "$LOG"   # Log klein halten
log "==== Update gestartet: $ZIP (Ordner $DIR) ===="

# Lebenszeichen: pi_cube und die Webseite halten ein Update fuer tot, wenn die Statusdatei 40 s nicht angefasst wurde
( while :; do sleep 4; touch "$ST" 2>/dev/null; done ) &
HB=$!

[ -n "$ZIP" ] && [ -f "$ZIP" ] || fail "Keine Update-Datei"
st check 10 "Datei pruefen"
# --- Stufe 1: das Zip selbst (noch nichts entpackt) -------------------------------------------------------------------
unzip -tq "$ZIP" >/dev/null 2>&1 || fail "Keine gueltige Zip-Datei (beschaedigt?)"
LIST=$(unzip -Z1 "$ZIP" 2>/dev/null) || fail "Zip nicht lesbar"
ENTRIES=$(unzip -Zl "$ZIP" 2>/dev/null | grep -E '^[-dlcbps][-rwxsStTa]{5,9} ') || fail "Zip nicht lesbar"
if printf '%s\n' "$LIST" | grep -qE '(^|/)\.\.(/|$)|^/'; then fail "Unzulaessige Pfade im Zip"; fi
if printf '%s\n' "$LIST" | grep -qvE '^[A-Za-z0-9._/-]+$'; then fail "Unzulaessige Zeichen in Dateinamen"; fi
if printf '%s\n' "$ENTRIES" | grep -qvE '^[-d]'; then fail "Zip enthaelt Verknuepfungen oder Sonderdateien"; fi
NFILES=$(printf '%s\n' "$ENTRIES" | grep -c '^-')
TOTSZ=$(printf '%s\n' "$ENTRIES" | grep '^-' | awk '{s+=$4} END{print s+0}')
MAXSZ=$(printf '%s\n' "$ENTRIES" | grep '^-' | awk '{if($4>m)m=$4} END{print m+0}')
[ "$NFILES" -le 800 ] || fail "Zu viele Dateien im Zip ($NFILES)"
[ "$MAXSZ" -le 8388608 ] || fail "Eine Datei im Zip ist groesser als 8 MB"
[ "$TOTSZ" -le 41943040 ] || fail "Zip ist entpackt groesser als 40 MB"
# nur Quelltext, Skripte, Bilder und Doku; keine fertigen Programme oder sonstige Dateien
BAD=$(printf '%s\n' "$LIST" | grep -v '/$' | grep -vE '(^|/)Makefile$|(^|/)FIRMWARE\.manifest$|\.(cpp|h|sh|md|png|py|xml|svg|patch|bat)$' | head -1)
[ -z "$BAD" ] || fail "Unzulaessige Datei im Zip: $(basename "$BAD")"
MK=$(printf '%s\n' "$LIST" | grep -E '(^|/)Makefile$' | awk '{print gsub("/","/") " " $0}' | sort -n | head -1 | cut -d' ' -f2-)
[ -n "$MK" ] || fail "Kein Makefile im Zip (ist das die Software des Wuerfels?)"
PREFIX=${MK%Makefile}
for need in pi_cube.cpp anim/anim.cpp cube-update.sh anim/version.cpp FIRMWARE.manifest; do
  printf '%s\n' "$LIST" | grep -qxF "${PREFIX}${need}" || fail "Im Zip fehlt $need (Zip mit make_firmware.sh erstellen)"
done
# Platz: Kopie des laufenden Ordners + entpackter Inhalt + Reserve
NEED_KB=$(( $(du -sk "$DIR" 2>/dev/null | cut -f1) + 2 * TOTSZ / 1024 + 51200 ))
AVAIL_KB=$(df -Pk "$PARENT" 2>/dev/null | awk 'NR==2{print $4}')
if [ -n "$AVAIL_KB" ] && [ "$AVAIL_KB" -lt "$NEED_KB" ]; then fail "Zu wenig Speicher: $((AVAIL_KB / 1024)) MB frei, $((NEED_KB / 1024)) MB noetig"; fi

st check 12 "Entpacken"
rm -rf "$XDIR" "$NEW"
mkdir -p "$XDIR" || fail "Kein Platz zum Entpacken"
unzip -q -o "$ZIP" -d "$XDIR" || fail "Entpacken fehlgeschlagen (Speicher voll?)"
SRC="$XDIR/${PREFIX%/}"
SRC=${SRC%/}
[ -f "$SRC/Makefile" ] || fail "Makefile nicht gefunden"
NEWVER=$(grep -o 'kVersion = "[^"]*"' "$SRC/anim/version.cpp" | head -1 | cut -d'"' -f2)
OLDVER=$(grep -o 'kVersion = "[^"]*"' "$DIR/anim/version.cpp" 2>/dev/null | head -1 | cut -d'"' -f2)
[ -n "$NEWVER" ] || fail "Keine Versionsnummer im Zip"
log "Version alt '$OLDVER', neu '$NEWVER'"

# --- Stufe 2: Pruefliste (FIRMWARE.manifest) --------------------------------------------------------------------------
st check 14 "Pruefliste pruefen"
MF="$SRC/FIRMWARE.manifest"
[ "$(sed -n 1p "$MF")" = "CubePi75-Firmware 1" ] || fail "Pruefliste hat ein unbekanntes Format"
[ "$(sed -n 2p "$MF")" = "product CubePi75" ] || fail "Diese Firmware ist nicht fuer den CubePi75"
MFVER=$(sed -n '3s/^version //p' "$MF")
printf '%s' "$MFVER" | grep -qE '^[0-9][0-9.]{0,3}$' || fail "Ungueltige Versionsnummer in der Pruefliste"
[ "$MFVER" = "$NEWVER" ] || fail "Version in Pruefliste ($MFVER) und Programm ($NEWVER) verschieden"
sed 1,3d "$MF" | LC_ALL=C sort >"$WORK/mf.want"
( cd "$SRC" && find . -type f ! -name FIRMWARE.manifest -print | sed 's#^\./##' | LC_ALL=C sort | xargs -d '\n' sha256sum | LC_ALL=C sort ) >"$WORK/mf.have" 2>/dev/null
if ! cmp -s "$WORK/mf.want" "$WORK/mf.have"; then
  DIFFL=$(diff "$WORK/mf.want" "$WORK/mf.have" | grep -m1 '^[<>]' | awk '{print $3}')
  fail "Pruefsumme stimmt nicht: ${DIFFL:-unbekannte Datei}"
fi
log "Pruefliste ok: Produkt CubePi75, Version $NEWVER, $NFILES Dateien, ${TOTSZ} Bytes"

st build 15 "Dateien vergleichen"
cp -a "$DIR" "$NEW" || fail "Kopieren fehlgeschlagen (Speicher voll?)"
CHANGED=0
FULL=0
while IFS= read -r -d '' f; do
  rel=${f#"$SRC"/}
  if ! cmp -s "$f" "$NEW/$rel" 2>/dev/null; then
    mkdir -p "$(dirname "$NEW/$rel")"
    cp --preserve=mode "$f" "$NEW/$rel"
    CHANGED=$((CHANGED + 1))
    [ "$rel" = Makefile ] && FULL=1
  fi
done < <(find "$SRC" -type f -print0)
log "$CHANGED Dateien geaendert, Neubau komplett: $FULL"
if [ "$CHANGED" = 0 ]; then fail "Version ${NEWVER} ist schon installiert (nichts geaendert)"; fi
if [ "$FULL" = 1 ]; then rm -rf "$NEW/obj" "$NEW/pi_cube"; fi

# Gesamtzahl der Uebersetzungsschritte schaetzen (Trockenlauf), fuer die Prozentanzeige
MARGS=(${CUBE_MAKE_ARGS:-})
TOTAL=$(make -C "$NEW" -n RGB_LIB="$RGB" "${MARGS[@]}" 2>/dev/null | grep -c -- ' -c -o ')
[ "$TOTAL" -ge 1 ] 2>/dev/null || TOTAL=1
log "Zu uebersetzen: $TOTAL Dateien"
st build 16 "Bauen (0/$TOTAL)"

N=0
RC=99
while IFS= read -r line; do
  case "$line" in
    MAKE_RC=*) RC=${line#MAKE_RC=}; continue ;;
  esac
  printf '%s\n' "$line" >>"$LOG"
  case "$line" in
    *' -c -o '*)
      N=$((N + 1))
      [ "$N" -gt "$TOTAL" ] && TOTAL=$N
      st build $((16 + 72 * N / TOTAL)) "Bauen ($N/$TOTAL)"
      ;;
  esac
done < <( { nice -n 19 make -C "$NEW" -j"$JOBS" RGB_LIB="$RGB" "${MARGS[@]}" 2>&1; echo "MAKE_RC=$?"; } )
if [ "$RC" != 0 ]; then
  ERRLINE=$(grep -E -m1 ' error: |undefined reference|No such file' "$LOG" | sed 's#^[^ ]*/##' | cut -c1-90)
  [ -n "$ERRLINE" ] || ERRLINE=$(grep -E 'Error|error' "$LOG" | tail -1 | cut -c1-90)
  fail "Bauen fehlgeschlagen: ${ERRLINE:-siehe $LOG}"
fi
[ -x "$NEW/pi_cube" ] || fail "Bauen ergab kein pi_cube"
st build 90 "Programm pruefen"
timeout 20 "$NEW/pi_cube" --list >/dev/null 2>&1 || fail "Neues Programm startet nicht"
chown -R "$OWNER:$(id -gn "$OWNER" 2>/dev/null || echo "$OWNER")" "$NEW" 2>/dev/null

st swap 92 "Version $NEWVER einsetzen"
rm -rf "$OLD"
mv "$DIR" "$OLD" || fail "Tauschen fehlgeschlagen"
if ! mv "$NEW" "$DIR"; then mv "$OLD" "$DIR"; fail "Tauschen fehlgeschlagen"; fi

rollback() {
  log "Neustart fehlgeschlagen: alte Version zurueck"
  "$SYSTEMCTL" stop cube 2>/dev/null
  rm -rf "$DIR.failed"
  mv "$DIR" "$DIR.failed" 2>/dev/null
  mv "$OLD" "$DIR"
  "$SYSTEMCTL" restart cube 2>/dev/null
  st error 100 "Neustart fehlgeschlagen, alte Version $OLDVER ist wieder aktiv"
  rm -rf "$DIR.failed"
  exit 1
}

st restart 95 "Neustart"
"$SYSTEMCTL" restart cube || rollback
sleep "${CUBE_SETTLE:-6}"
"$SYSTEMCTL" is-active --quiet cube || rollback
PID1=$("$SYSTEMCTL" show -p MainPID --value cube 2>/dev/null)
sleep "${CUBE_SETTLE:-6}"
"$SYSTEMCTL" is-active --quiet cube || rollback
PID2=$("$SYSTEMCTL" show -p MainPID --value cube 2>/dev/null)
[ "$PID1" = "$PID2" ] || rollback        # Neustart-Schleife: der Dienst wurde zwischendurch erneut gestartet
if [ -n "$HEALTH_URL" ] && command -v curl >/dev/null 2>&1; then
  OKH=0
  for i in 1 2 3 4 5 6; do
    if curl -s -m 3 "$HEALTH_URL" | grep -q '"anim"'; then OKH=1; break; fi
    sleep 2
  done
  [ "$OKH" = 1 ] || rollback
fi

rm -f "$ZIP"
rm -rf "$DIR.failed"
st done 100 "Version $NEWVER"
log "==== Update fertig: $OLDVER -> $NEWVER ===="
