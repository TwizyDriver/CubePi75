#!/bin/bash
# Erststart des CubePi75-Images (einmalig, cube-firstboot.service, vor NetworkManager und cube-net):
#   - legt /etc/cube-net.conf an (Hotspot-Name und -Passwort). Ohne Vorgabe wird ein Zufallspasswort erzeugt und in die Datei
#     CUBE-HOTSPOT.txt auf der Boot-Partition geschrieben (am PC lesbar, wenn die SD-Karte dort steckt).
#   - liest optional /boot/firmware/cube-config.txt (vom Nutzer vor dem ersten Start auf die Boot-Partition gelegt) und loescht sie danach:
#         hotspot_name=Cube75            Name des Hotspots (1 bis 32 Zeichen)
#         hotspot_passwort=geheim123     Passwort des Hotspots (8 bis 63 Zeichen)
#         ssh_passwort=...               Kennwort fuer Benutzer cube75 und SSH einschalten
#         wlan_land=DE                   WLAN-Land (Zwei-Buchstaben-Code)
#   - leere Datei 'ssh' auf der Boot-Partition schaltet SSH ein (Anmeldung dann mit Schluessel oder ssh_passwort).
# Werte werden nur als Text gelesen, nie als Shell-Befehle ausgefuehrt.
set -u
BOOT=${CUBE_BOOT:-/boot/firmware}
CONF=${CUBE_NET_CONF:-/etc/cube-net.conf}
DONE=${CUBE_FIRSTBOOT_DONE:-/var/lib/cube-firstboot.done}
USER_NAME=cube75
CFG=$BOOT/cube-config.txt
log() { echo "cube-firstboot: $*"; }

[ -e "$DONE" ] && exit 0

val() {  # Wert eines Schluessels aus cube-config.txt (Zeilen schluessel=wert, # = Kommentar, Windows-Zeilenende erlaubt)
  [ -r "$CFG" ] || return 0
  tr -d '\r' <"$CFG" | grep -v '^[[:space:]]*#' \
    | sed -n -E "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*(.*[^[:space:]])[[:space:]]*$/\1/p" | head -1
}

# --- Hotspot ---
if [ ! -e "$CONF" ]; then
  SSID=$(val hotspot_name); PASS=$(val hotspot_passwort); GEN=0
  if [ -z "$SSID" ]; then SSID=Cube75; fi
  if [ "${#SSID}" -gt 32 ]; then log "hotspot_name zu lang, nehme Cube75"; SSID=Cube75; fi
  if [ -n "$PASS" ] && { [ "${#PASS}" -lt 8 ] || [ "${#PASS}" -gt 63 ]; }; then
    log "hotspot_passwort muss 8 bis 63 Zeichen haben, erzeuge ein Zufallspasswort"; PASS=""
  fi
  if [ -z "$PASS" ]; then
    PASS=$(LC_ALL=C tr -dc 'abcdefghjkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789' </dev/urandom | head -c 10)
    GEN=1
  fi
  {
    echo "# vom Erststart (cube-firstboot) erzeugt; Aenderung: Datei bearbeiten, dann sudo systemctl restart cube-net"
    printf 'HOTSPOT_SSID=%q\n' "$SSID"
    printf 'HOTSPOT_PASS=%q\n' "$PASS"
    echo "WAIT_S=30      # so lange auf das bekannte WLAN warten (Sekunden), bevor der Hotspot aufgemacht wird"
    echo "RETRY_S=600    # im Hotspot-Betrieb alle so viele Sekunden das WLAN erneut versuchen (nur wenn kein Geraet am Hotspot haengt)"
  } >"$CONF"
  chmod 600 "$CONF"
  if [ "$GEN" = 1 ]; then
    {
      printf 'CubePi75: Hotspot\r\n\r\n'
      printf 'Wenn der Wuerfel kein bekanntes WLAN findet, macht er einen eigenen WLAN-Zugang auf:\r\n'
      printf '  Name:     %s\r\n  Passwort: %s\r\n\r\n' "$SSID" "$PASS"
      printf 'Mit dem Handy verbinden, dann im Browser http://10.42.0.1 oeffnen (WLAN einrichten unter /wlan).\r\n'
      printf 'Diese Datei kann geloescht werden, wenn das Passwort notiert ist; das Passwort steht auch in /etc/cube-net.conf.\r\n'
    } >"$BOOT/CUBE-HOTSPOT.txt"
    log "Hotspot-Passwort erzeugt (Datei CUBE-HOTSPOT.txt auf der Boot-Partition)"
  else
    log "Hotspot-Passwort aus cube-config.txt uebernommen"
  fi
fi

# --- WLAN-Land ---
LAND=$(val wlan_land | tr 'a-z' 'A-Z')
if printf '%s' "$LAND" | grep -qE '^[A-Z]{2}$'; then
  if grep -q 'cfg80211.ieee80211_regdom=' "$BOOT/cmdline.txt"; then
    sed -i -E "s/cfg80211\.ieee80211_regdom=[A-Za-z0-9]+/cfg80211.ieee80211_regdom=$LAND/" "$BOOT/cmdline.txt"
  else
    sed -i -E "1s/\$/ cfg80211.ieee80211_regdom=$LAND/" "$BOOT/cmdline.txt"
  fi
  iw reg set "$LAND" 2>/dev/null || true
  log "WLAN-Land $LAND"
elif [ -n "$LAND" ]; then
  log "wlan_land ungueltig (zwei Buchstaben erwartet), bleibt beim Standard"
fi

# --- SSH ---
WANT_SSH=0
SSHPW=$(val ssh_passwort)
if [ -n "$SSHPW" ]; then
  if printf '%s:%s\n' "$USER_NAME" "$SSHPW" | chpasswd; then WANT_SSH=1; log "Kennwort fuer $USER_NAME gesetzt"; else log "Kennwort setzen fehlgeschlagen"; fi
fi
for f in "$BOOT/ssh" "$BOOT/ssh.txt"; do
  [ -e "$f" ] && { WANT_SSH=1; rm -f "$f"; }
done
if [ "$WANT_SSH" = 1 ]; then
  ssh-keygen -A >/dev/null 2>&1 || true
  systemctl enable ssh.service >/dev/null 2>&1 || true
  systemctl start --no-block ssh.service || true   # --no-block: ssh wartet auf das Netz, das wiederum auf diesen Dienst
  log "SSH eingeschaltet"
fi

# --- aufraeumen ---
rm -f "$CFG"
mkdir -p "$(dirname "$DONE")"
: >"$DONE"
log "fertig"
exit 0
