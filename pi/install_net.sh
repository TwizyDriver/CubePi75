#!/bin/bash
# Richtet das WLAN-Verhalten des Wuerfels ein (cube-net.service): bekanntes WLAN, sonst eigener Hotspot.
#   ./install_net.sh [SSID]            installieren; das Hotspot-Passwort wird abgefragt (mindestens 8 Zeichen, steht nicht in der Shell-Historie)
#   ./install_net.sh SSID PASSWORT     ohne Rueckfrage
#   ./install_net.sh --status          Zustand zeigen
#   ./install_net.sh --remove          Dienst und Hotspot-Profil entfernen
# Danach ./install_service.sh noch einmal ausfuehren, damit der Wuerfel das WLAN-Symbol zeigt (Option --net-status).
set -e
DIR=$(cd "$(dirname "$0")" && pwd)
CONF=/etc/cube-net.conf
UNIT=/etc/systemd/system/cube-net.service

case "$1" in
  --status)
    systemctl status cube-net --no-pager | head -8 || true
    echo "Statusdatei: $(cat /run/cube/net_status 2>/dev/null || echo fehlt)"
    nmcli -t -f DEVICE,STATE,CONNECTION device | grep -E '^wlan0' || true
    journalctl -u cube-net --no-pager -n 15 || true
    exit 0 ;;
  --remove)
    sudo systemctl disable --now cube-net 2>/dev/null || true
    sudo nmcli connection delete cube-hotspot 2>/dev/null || true
    sudo rm -f "$UNIT" "$CONF"
    sudo systemctl daemon-reload
    echo "Entfernt."
    exit 0 ;;
esac

command -v nmcli >/dev/null || { echo "NetworkManager (nmcli) fehlt, dieses Script braucht ihn." >&2; exit 1; }
SSID=${1:-Cube75}
PASS=$2
if [ -z "$PASS" ]; then
  read -r -s -p "Passwort fuer den Hotspot '$SSID' (mindestens 8 Zeichen): " PASS; echo
  read -r -s -p "Noch einmal: " PASS2; echo
  [ "$PASS" = "$PASS2" ] || { echo "Passwoerter verschieden." >&2; exit 1; }
fi
[ "${#PASS}" -ge 8 ] && [ "${#PASS}" -le 63 ] || { echo "Das Passwort muss 8 bis 63 Zeichen haben." >&2; exit 1; }
[ "${#SSID}" -ge 1 ] && [ "${#SSID}" -le 32 ] || { echo "Die SSID muss 1 bis 32 Zeichen haben." >&2; exit 1; }

# Hotspot braucht dnsmasq-base (vergibt Adressen ans Handy), iw (zeigt Geraete am Hotspot)
MISSING=""
dpkg -s dnsmasq-base >/dev/null 2>&1 || MISSING="$MISSING dnsmasq-base"
command -v iw >/dev/null 2>&1 || MISSING="$MISSING iw"
if [ -n "$MISSING" ]; then
  echo "Installiere fehlende Pakete:$MISSING"
  sudo apt-get install -y $MISSING
fi

{
  echo "# vom install_net.sh erzeugt; Aenderung: Datei bearbeiten, dann sudo systemctl restart cube-net"
  printf 'HOTSPOT_SSID=%q\n' "$SSID"
  printf 'HOTSPOT_PASS=%q\n' "$PASS"
  echo "WAIT_S=30      # so lange auf das bekannte WLAN warten (Sekunden), bevor der Hotspot aufgemacht wird"
  echo "RETRY_S=600    # im Hotspot-Betrieb alle so viele Sekunden das WLAN erneut versuchen (nur wenn kein Geraet am Hotspot haengt)"
} | sudo tee "$CONF" >/dev/null
sudo chmod 600 "$CONF"

sudo tee "$UNIT" >/dev/null <<UNITEOF
[Unit]
Description=Wuerfel: WLAN oder eigener Hotspot
After=NetworkManager.service
Wants=NetworkManager.service

[Service]
Type=simple
ExecStart=$DIR/cube-net.sh
Restart=on-failure
RestartSec=5

[Install]
WantedBy=multi-user.target
UNITEOF
sudo systemctl daemon-reload
sudo systemctl enable --now cube-net
echo "Dienst cube-net laeuft. Hotspot-Name: $SSID. Zustand: ./install_net.sh --status   Log: sudo journalctl -u cube-net -f"
echo "Jetzt noch ./install_service.sh ausfuehren (Wuerfel zeigt das WLAN-Symbol beim Start)."
