#!/bin/bash
# cube-net.sh: sorgt beim Start fuer WLAN am Wuerfel. Laeuft als Dienst (cube-net.service, siehe install_net.sh).
#   1. wartet WAIT_S Sekunden auf das bekannte WLAN (NetworkManager), probiert dann alle gespeicherten WLAN-Profile einzeln
#   2. klappt das nicht: eigener Hotspot (SSID/Passwort aus /etc/cube-net.conf), Handy verbinden, Webseite unter http://10.42.0.1
#   3. im Hotspot-Betrieb wird alle RETRY_S Sekunden das WLAN neu versucht, aber nur, wenn gerade kein Geraet am Hotspot haengt
# Status fuer pi_cube (--net-status): Datei /run/cube/net_status, erstes Wort suche | verbunden | hotspot
# Webseite /wlan (pi_cube): Netze suchen, verbinden, vergessen. pi_cube legt dazu /run/cube/net_request ab (Zeilen: connect|forget|scan, SSID/Name,
# Passwort), dieses Script arbeitet sie ab und schreibt net_result, wifi_list (SSID, Signal, Sicherheit, Tab-getrennt) und wifi_saved.
#   sudo ./cube-net.sh --hotspot-test [Sekunden]   Hotspot jetzt probeweise aufmachen (Standard 120 s), danach zurueck ins WLAN.
#                                                 ACHTUNG: eine SSH-Sitzung ueber WLAN bricht dabei ab (Kabel-SSH nicht).
CONF=${CUBE_NET_CONF:-/etc/cube-net.conf}
STATUS=${CUBE_NET_STATUS:-/run/cube/net_status}
IF=wlan0
CON=cube-hotspot
HOTSPOT_SSID=Cube75
HOTSPOT_PASS=
WAIT_S=30
RETRY_S=600
POLL_S=10
LOST_S=60
TICK=2
DIR=$(dirname "$STATUS")
REQ=$DIR/net_request
RESULT=$DIR/net_result
LIST=$DIR/wifi_list
SAVED=$DIR/wifi_saved
MODE=
FAST=
REEVAL=
ROUTE=${CUBE_NET_ROUTE:-/proc/net/route}
NAPF=${CUBE_NET_FIFO:-/run/cube/nap.fifo}
# shellcheck disable=SC1090
[ -r "$CONF" ] && . "$CONF"

log() { echo "cube-net: $*"; }
set_status() {
  mkdir -p "$(dirname "$STATUS")"
  printf '%s\n' "$*" > "$STATUS.tmp" && mv -f "$STATUS.tmp" "$STATUS"
  chmod 644 "$STATUS" 2>/dev/null
}
set_result() {  # erstes Wort: verbinde | ok | fehler | info
  printf '%s\n' "$*" > "$RESULT.tmp" && mv -f "$RESULT.tmp" "$RESULT"
  chmod 644 "$RESULT" 2>/dev/null
}
refresh_list() {  # Ergebnis des letzten Suchlaufs (ohne neuen Suchlauf) als SSID<TAB>Signal<TAB>Sicherheit, staerkste zuerst
  nmcli -t -f SSID,SIGNAL,SECURITY device wifi list ifname "$IF" --rescan no 2>/dev/null | awk '
    { gsub(/\\:/, "\001"); n = split($0, f, ":"); ssid = f[1]; gsub(/\001/, ":", ssid)
      if (ssid != "" && (!(ssid in best) || f[2] + 0 > best[ssid] + 0)) { best[ssid] = f[2]; sec[ssid] = f[3] } }
    END { for (s in best) printf "%s\t%s\t%s\n", s, best[s], sec[s] }' | sort -t "$(printf '\t')" -k2,2nr > "$LIST.tmp"
  mv -f "$LIST.tmp" "$LIST"; chmod 644 "$LIST" 2>/dev/null
}
refresh_saved() {  # gespeicherte WLAN-Profile (ohne den Hotspot)
  nmcli -t -f NAME,TYPE connection show 2>/dev/null | awk -F: -v h="$CON" '$2=="802-11-wireless" && $1!=h {print $1}' > "$SAVED.tmp"
  mv -f "$SAVED.tmp" "$SAVED"; chmod 644 "$SAVED" 2>/dev/null
}
# Name des WLAN-Profils, wenn wlan0 als Client verbunden ist (nicht als Hotspot), sonst Fehlerstatus
client_name() {
  local st c
  st=$(nmcli -g GENERAL.STATE device show "$IF" 2>/dev/null | head -1)
  case "$st" in 100*) ;; *) return 1 ;; esac
  c=$(nmcli -g GENERAL.CONNECTION device show "$IF" 2>/dev/null | head -1)
  [ -n "$c" ] && [ "$c" != "$CON" ] || return 1
  printf '%s' "$c"
}
# Fork-frei (kein neuer Prozess): jeder Prozessstart, auch ein kurzer nmcli, stoert die Matrix-Ausgabe sichtbar (gemessen am 23.12.:
# nmcli alle 10 s = Flackern im 10-s-Takt). Im Normalbetrieb deshalb nur Shell-Eigenbefehle.
client_up() {  # wlan0 hat eine Standardroute = als Client verbunden (der Hotspot hat keine)
  local ifc dest rest
  while read -r ifc dest rest; do
    [ "$ifc" = "$IF" ] && [ "$dest" = 00000000 ] && return 0
  done < "$ROUTE"
  return 1
}
init_nap() { mkdir -p "$(dirname "$NAPF")"; [ -p "$NAPF" ] || mkfifo "$NAPF"; exec {NAPFD}<>"$NAPF"; }
nap() { read -r -t "$1" -u "$NAPFD" _; true; }   # Warten ohne sleep-Prozess
my_ip() { ip -4 -o addr show dev "$IF" 2>/dev/null | awk '{print $4}' | cut -d/ -f1 | head -1; }
wait_client() {  # $1 = Sekunden
  local i=0
  while [ "$i" -lt "$1" ]; do
    client_up && return 0
    nap 1
    i=$((i + 1))
  done
  client_up
}
try_known() {  # alle gespeicherten WLAN-Profile der Reihe nach hochfahren (umgeht die Wartesperre der Selbstverbindung)
  nmcli radio wifi on >/dev/null 2>&1
  nmcli device wifi rescan ifname "$IF" >/dev/null 2>&1
  local p
  nmcli -t -f NAME,TYPE connection show 2>/dev/null | awk -F: -v h="$CON" '$2=="802-11-wireless" && $1!=h {print $1}' | while IFS= read -r p; do
    client_up && break
    log "versuche WLAN-Profil '$p'"
    nmcli -w 20 connection up id "$p" >/dev/null 2>&1
  done
}
start_hotspot() {
  if [ "${#HOTSPOT_PASS}" -lt 8 ]; then log "Hotspot-Passwort fehlt oder ist kuerzer als 8 Zeichen (siehe $CONF)"; return 1; fi
  nmcli connection down "$CON" >/dev/null 2>&1
  nmcli connection delete "$CON" >/dev/null 2>&1
  nmcli connection add type wifi ifname "$IF" con-name "$CON" autoconnect no ssid "$HOTSPOT_SSID" \
    802-11-wireless.mode ap 802-11-wireless.band bg 802-11-wireless.channel 6 \
    ipv4.method shared ipv4.addresses 10.42.0.1/24 ipv6.method disabled \
    wifi-sec.key-mgmt wpa-psk wifi-sec.psk "$HOTSPOT_PASS" wifi-sec.proto rsn wifi-sec.pairwise ccmp wifi-sec.group ccmp >/dev/null || return 1
  nmcli connection up "$CON" >/dev/null 2>&1
}
hotspot_clients() {  # Anzahl Geraete am Hotspot; 99, wenn nicht feststellbar (iw fehlt): dann nie automatisch zurueckschalten
  command -v iw >/dev/null 2>&1 || { echo 99; return; }
  iw dev "$IF" station dump 2>/dev/null | grep -c '^Station'
}
stop_hotspot() { nmcli connection down "$CON" >/dev/null 2>&1; }

# ---- Anfragen der Webseite
do_connect() {  # $1 = SSID, $2 = Passwort (leer = offenes Netz), $3 = "hidden" fuer ein verstecktes Netz
  local ssid=$1 pass=$2 out rc msg hid=""
  [ "$3" = hidden ] && hid="hidden yes"
  log "Anfrage: verbinde mit '$ssid'"
  set_result "verbinde $ssid"
  set_status "suche"
  stop_hotspot
  # Das Netz kann von der App (Handy-Suche) kommen und in der Liste des Wuerfels fehlen: nach dem Abschalten
  # des Hotspots neu suchen und bis zu 12 s warten, bis es auftaucht (bei verstecktem Netz entfaellt das).
  if [ -z "$hid" ]; then
    local i
    nmcli device wifi rescan ifname "$IF" >/dev/null 2>&1
    for i in 1 2 3 4 5 6; do
      sleep 2
      nmcli -t -f SSID device wifi list ifname "$IF" --rescan no 2>/dev/null | grep -qxF "$ssid" && break
    done
  fi
  nmcli connection delete id "$ssid" >/dev/null 2>&1   # altes Profil gleichen Namens (z. B. falsches Passwort) ersetzen
  if [ -n "$pass" ]; then
    out=$(nmcli -w 30 device wifi connect "$ssid" password "$pass" ifname "$IF" $hid 2>&1); rc=$?
  else
    out=$(nmcli -w 30 device wifi connect "$ssid" ifname "$IF" $hid 2>&1); rc=$?
  fi
  if [ "$rc" -eq 0 ] && wait_client 20; then
    set_result "ok $ssid $(my_ip)"
    log "verbunden mit '$ssid'"
  else
    case "$out" in
      *ecret*|*assword*|*4-way*|*802.1X*) msg="Passwort falsch?" ;;
      *"No network"*|*"not found"*) msg="Netz nicht gefunden" ;;
      *) msg="Verbindung fehlgeschlagen" ;;
    esac
    log "Verbinden mit '$ssid' fehlgeschlagen: $out"
    set_result "fehler $ssid $msg"
    nmcli connection delete id "$ssid" >/dev/null 2>&1
    if [ "$MODE" = hotspot ]; then FAST=1; else try_known; fi
  fi
  refresh_saved
}
do_forget() {
  local name=$1
  if [ -z "$name" ] || [ "$name" = "$CON" ]; then return; fi
  log "Anfrage: vergesse '$name'"
  nmcli connection delete id "$name" >/dev/null 2>&1 && set_result "ok vergessen $name" || set_result "fehler $name nicht gefunden"
  refresh_saved
}
do_scan() {
  log "Anfrage: neu suchen"
  set_result "info Suche laeuft"
  if [ "$MODE" = hotspot ]; then   # eine Funkeinheit: fuer den Suchlauf den Hotspot kurz abschalten (Handy verliert kurz die Verbindung)
    stop_hotspot
    nmcli device wifi rescan ifname "$IF" >/dev/null 2>&1
    nap 7
    refresh_list
    FAST=1
  else
    nmcli device wifi rescan ifname "$IF" >/dev/null 2>&1
    nap 5
    refresh_list
  fi
  set_result "info Suche beendet"
}
handle_request() {
  local RL act
  mapfile -t RL < "$REQ"
  rm -f "$REQ"
  act=${RL[0]}
  case "$act" in
    connect) do_connect "${RL[1]}" "${RL[2]}" "${RL[3]}"; REEVAL=1 ;;   # Zustand hat sich geaendert: Hauptschleife neu auswerten
    forget) do_forget "${RL[1]}" ;;
    scan) do_scan; [ "$MODE" = hotspot ] && REEVAL=1 ;;
  esac
}

if [ "$1" = "--hotspot-test" ]; then
  T=${2:-120}
  log "Hotspot-Test fuer $T s"
  start_hotspot && set_status "hotspot $HOTSPOT_SSID 10.42.0.1" || set_status "hotspot fehlgeschlagen"
  sleep "$T"
  stop_hotspot
  try_known
  if n=$(client_name); then set_status "verbunden $n $(my_ip)"; else set_status "suche"; fi
  log "Hotspot-Test beendet"
  exit 0
fi

init_nap
rfkill unblock wifi >/dev/null 2>&1
stop_hotspot
rm -f "$REQ"
set_status "suche"
refresh_saved
log "Start, warte bis $WAIT_S s auf das WLAN"
while true; do
  up=0
  if [ -n "$FAST" ]; then
    FAST=
  elif wait_client "$WAIT_S" || { try_known; wait_client 10; }; then
    up=1
  fi
  if [ "$up" = 1 ] || client_up; then
    MODE=client
    n=$(client_name); ip=$(my_ip)
    log "verbunden: $n $ip"
    set_status "verbunden $n $ip"
    refresh_list
    why=lost; lost=0
    while [ "$lost" -lt "$LOST_S" ]; do   # WLAN beobachten (ohne Prozessstart); LOST_S Sekunden weg = Hotspot
      nap "$TICK"
      if [ -e "$REQ" ]; then handle_request; if [ -n "$REEVAL" ]; then REEVAL=; why=req; break; fi; fi
      if client_up; then lost=0; else lost=$((lost + TICK)); fi
    done
    [ "$why" = req ] && continue
    log "WLAN verloren"
  fi
  refresh_list
  if start_hotspot; then
    MODE=hotspot
    log "Hotspot '$HOTSPOT_SSID' laeuft (http://10.42.0.1)"
    set_status "hotspot $HOTSPOT_SSID 10.42.0.1"
  else
    log "Hotspot konnte nicht gestartet werden"
    set_status "hotspot fehlgeschlagen"
    nap 60
    continue
  fi
  waited=0
  while true; do
    nap "$TICK"
    if [ -e "$REQ" ]; then handle_request; if [ -n "$REEVAL" ]; then REEVAL=; break; fi; fi
    if client_up; then log "WLAN ist da (von aussen verbunden)"; break; fi   # z. B. per nmcli ein neues WLAN gespeichert
    waited=$((waited + TICK))
    if [ "$waited" -ge "$RETRY_S" ]; then
      c=$(hotspot_clients)
      if [ "$c" -eq 0 ]; then log "kein Geraet am Hotspot, versuche das WLAN erneut"; stop_hotspot; break; fi
      waited=0   # jemand ist verbunden: spaeter noch einmal nachsehen
    fi
  done
  [ "$MODE" = hotspot ] && ! client_up && [ -z "$FAST" ] && stop_hotspot
done
