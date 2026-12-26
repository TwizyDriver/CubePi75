#!/bin/bash
# cube-pad.sh: Bluetooth-Controller (z. B. 8BitDo) suchen, koppeln, verbinden, vergessen. pi_cube startet es fuer die Seite /controller
# als eigenen Dienst (systemd-run --unit=cube-pad), immer mit genau einem Auftrag:
#   cube-pad.sh scan              Umgebung 12 s absuchen, Liste neu schreiben
#   cube-pad.sh pair  AA:BB:...   koppeln, als vertrauenswuerdig merken und verbinden (Controller vorher in den Kopplungsmodus bringen)
#   cube-pad.sh connect AA:BB:... bereits gekoppelten Controller verbinden
#   cube-pad.sh forget AA:BB:...  Kopplung loeschen
#   cube-pad.sh list              nur die Liste auffrischen
#   cube-pad.sh bt-on | bt-off    Bluetooth des Pi ein- bzw. ausschalten (Schalter auf der Seite und in der App; bleibt nach Neustart)
# Ergebnis fuer pi_cube: $CUBE_PAD_DIR (Standard /run/cube): pad_result (erstes Wort bezig | ok | fehler) und pad_list
# (je Zeile: MAC <TAB> Name <TAB> gekoppelt 0/1 <TAB> verbunden 0/1 <TAB> Controller 0/1).
# Voraussetzung: sudo apt install bluez (bei Raspberry Pi OS meist schon da).
DIR=${CUBE_PAD_DIR:-/run/cube}
LIST=$DIR/pad_list
RESULT=$DIR/pad_result
LOG=${CUBE_PAD_LOG:-/var/tmp/cube-pad.log}
BTCTL=${CUBE_BTCTL:-bluetoothctl}
CMD=${1:-list}
MAC=${2:-}

mkdir -p "$DIR" 2>/dev/null
set_result() {
  printf '%s\n' "$*" >"$RESULT.tmp" && mv -f "$RESULT.tmp" "$RESULT"
  chmod 644 "$RESULT" 2>/dev/null
}
log() { printf '%s %s\n' "$(date '+%F %T')" "$*" >>"$LOG"; }

if ! command -v "$BTCTL" >/dev/null 2>&1; then
  set_result "fehler Bluetooth-Programm fehlt. Auf dem Pi: sudo apt install bluez"
  exit 1
fi
case "$CMD" in
  pair|connect|forget) printf '%s' "$MAC" | grep -qE '^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$' || { set_result "fehler ungueltige Adresse"; exit 1; } ;;
  scan|list|bt-on|bt-off) ;;
  *) set_result "fehler unbekannter Auftrag"; exit 1 ;;
esac

# Schalter: Bluetooth aus = Adapter ausschalten und per rfkill sperren (die Sperre merkt sich der Pi ueber Neustarts)
if [ "$CMD" = bt-off ]; then
  "$BTCTL" power off >/dev/null 2>&1
  rfkill block bluetooth 2>/dev/null
  log "bluetooth aus"
  set_result "ok Bluetooth ausgeschaltet"
  exit 0
fi
if [ "$CMD" != bt-on ]; then
  # alle anderen Auftraege brauchen eingeschaltetes Bluetooth (nicht still selbst einschalten: der Schalter gilt)
  if rfkill list bluetooth 2>/dev/null | grep -q 'Soft blocked: yes'; then
    [ "$CMD" = list ] || set_result "fehler Bluetooth ist ausgeschaltet. Oben den Schalter einschalten."
    exit 1
  fi
fi

# Bluetooth einschalten (rfkill, Dienst, Adapter)
rfkill unblock bluetooth 2>/dev/null
systemctl start bluetooth 2>/dev/null
for _ in 1 2 3 4 5; do "$BTCTL" show 2>/dev/null | grep -q 'Powered:' && break; sleep 1; done
if ! "$BTCTL" show 2>/dev/null | grep -q 'Powered:'; then
  set_result "fehler Kein Bluetooth-Adapter gefunden (Dienst bluetooth laeuft nicht?)"
  exit 1
fi
"$BTCTL" power on >/dev/null 2>&1
if [ "$CMD" = bt-on ]; then log "bluetooth an"; set_result "ok Bluetooth eingeschaltet"; exit 0; fi

refresh_list() {   # alle dem Adapter bekannten Geraete mit Namen
  : >"$LIST.tmp"
  "$BTCTL" devices 2>/dev/null | while read -r _ mac name; do
    [ -n "$mac" ] || continue
    info=$("$BTCTL" info "$mac" 2>/dev/null)
    paired=0; conn=0; gp=0
    echo "$info" | grep -q 'Paired: yes' && paired=1
    echo "$info" | grep -q 'Connected: yes' && conn=1
    echo "$info" | grep -qE 'Icon: input-(gaming|joystick)' && gp=1
    # Vor dem Koppeln kennt BlueZ das Symbol oft noch nicht: dann am Namen erkennen (8BitDo, Controller, Gamepad, Joy-Con ...)
    [ "$gp" = 1 ] || echo "$name" | grep -qiE '8bitdo|controller|gamepad|joystick|joy-con|dualshock|dualsense|wireless pad|xbox|pro controller' && gp=1
    printf '%s\t%s\t%s\t%s\t%s\n' "$mac" "$name" "$paired" "$conn" "$gp" >>"$LIST.tmp"
  done
  sort -t "$(printf '\t')" -k5,5nr -k3,3nr "$LIST.tmp" >"$LIST.tmp2" 2>/dev/null && mv -f "$LIST.tmp2" "$LIST"
  rm -f "$LIST.tmp"
  chmod 644 "$LIST" 2>/dev/null
}
state_of() {   # ok, wenn das Geraet gekoppelt UND verbunden ist
  local info
  info=$("$BTCTL" info "$1" 2>/dev/null)
  echo "$info" | grep -q 'Paired: yes' && echo "$info" | grep -q 'Connected: yes'
}

log "== $CMD $MAC"
case "$CMD" in
  list)
    refresh_list
    ;;
  scan)
    set_result "bezig Suche laeuft (12 s) ..."
    "$BTCTL" --timeout 12 scan on >>"$LOG" 2>&1
    refresh_list
    set_result "ok Suche beendet"
    ;;
  pair)
    set_result "bezig Koppeln mit $MAC ... (Controller muss im Kopplungsmodus sein)"
    {
      echo "power on"
      echo "agent NoInputNoOutput"
      echo "default-agent"
      echo "pairable on"
      echo "scan on"
      sleep 3
      echo "pair $MAC"
      sleep 12
      echo "trust $MAC"
      sleep 1
      echo "connect $MAC"
      sleep 8
      echo "scan off"
      echo "quit"
    } | "$BTCTL" >>"$LOG" 2>&1
    refresh_list
    if state_of "$MAC"; then set_result "ok Controller gekoppelt und verbunden"
    elif "$BTCTL" info "$MAC" 2>/dev/null | grep -q 'Paired: yes'; then set_result "fehler Gekoppelt, aber nicht verbunden. Controller aus- und wieder einschalten."
    else set_result "fehler Koppeln hat nicht geklappt. Controller im Kopplungsmodus (LED laeuft) und nahe am Wuerfel? Dann nochmal."
    fi
    ;;
  connect)
    set_result "bezig Verbinde $MAC ..."
    "$BTCTL" trust "$MAC" >>"$LOG" 2>&1
    "$BTCTL" connect "$MAC" >>"$LOG" 2>&1
    sleep 2
    refresh_list
    if state_of "$MAC"; then set_result "ok Verbunden"; else set_result "fehler Verbinden hat nicht geklappt (Controller eingeschaltet?)"; fi
    ;;
  forget)
    "$BTCTL" disconnect "$MAC" >>"$LOG" 2>&1
    "$BTCTL" remove "$MAC" >>"$LOG" 2>&1
    refresh_list
    set_result "ok Kopplung geloescht"
    ;;
esac
tail -n 300 "$LOG" >"$LOG.tmp" 2>/dev/null && mv -f "$LOG.tmp" "$LOG"
exit 0
