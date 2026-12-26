#!/bin/sh
# Richtet den Wuerfel als Dienst ein: startet beim Einschalten von selbst, startet bei Absturz neu.
#   ./install_service.sh                    installieren und starten (Standardoptionen)
#   ./install_service.sh "--six --web ..."  mit eigenen Optionen fuer pi_cube
#   ./install_service.sh --print            nur die Dienstdatei anzeigen
#   ./install_service.sh --remove           Dienst entfernen
# Die Optionen stehen danach in /etc/systemd/system/cube.service (Aenderung: Datei bearbeiten, dann
# sudo systemctl daemon-reload && sudo systemctl restart cube).
set -e
DIR=$(cd "$(dirname "$0")" && pwd)
DEFAULT="--six --web --gl --pace --led-slowdown-gpio=2 --led-pwm-lsb-nanoseconds=160 --led-limit-refresh=75 --led-brightness=100 --led-no-drop-privs --imu --imu-gl --net-status /run/cube/net_status"
UNIT=/etc/systemd/system/cube.service

make_unit() {
cat <<UNITEOF
[Unit]
Description=HUB75-Wuerfel (pi_cube)
# Der Wuerfel startet sofort (zeigt das WLAN-Symbol), er wartet nicht auf das Netz und nicht auf cube-net.service (Messung 26.12.: spart ca. 5-9 s);
# cube-net.service (install_net.sh) startet parallel dazu und meldet den Zustand ueber /run/cube/net_status
Wants=cube-net.service

[Service]
Type=simple
WorkingDirectory=$DIR
# CPU-Takt fest auf Maximum: im Leerlauf (ondemand) taktet der Pi herunter und die Panel-Ausgabe wird dann langsamer
ExecStartPre=-/bin/sh -c "echo performance | tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor"
ExecStart=$DIR/pi_cube $1
Restart=on-failure
RestartSec=5
# Ctrl-C-artiges Beenden, damit die Panels dunkel werden
KillSignal=SIGINT
TimeoutStopSec=10

[Install]
WantedBy=multi-user.target
UNITEOF
}

case "$1" in
  --print) make_unit "${2:-$DEFAULT}"; exit 0 ;;
  --remove)
    sudo systemctl disable --now cube 2>/dev/null || true
    sudo rm -f "$UNIT"
    sudo systemctl daemon-reload
    echo "Dienst entfernt."
    exit 0 ;;
esac

[ -x "$DIR/pi_cube" ] || { echo "pi_cube fehlt: erst make ausfuehren" >&2; exit 1; }
make_unit "${1:-$DEFAULT}" | sudo tee "$UNIT" >/dev/null
sudo systemctl daemon-reload
sudo systemctl enable --now cube
echo "Dienst laeuft. Anzeigen: sudo journalctl -u cube -f    Stoppen: sudo systemctl stop cube"
