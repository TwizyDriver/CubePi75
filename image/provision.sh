#!/bin/bash
# Richtet das Raspberry-Pi-OS-Lite-System fuer den Wuerfel ein. Laeuft IM Image (chroot), gestartet von build-image.sh.
# Nicht fuer Nutzer gedacht. Das Ergebnis entspricht der Anleitung in pi/README.md, Abschnitte 1, 2 und 7 (WLAN/Hotspot, Dienst, Bluetooth),
# nur ohne Handarbeit: Benutzer cube75, Rechnername Cube75, Anzeige-Bibliothek und Programm sind gebaut, beide Dienste eingeschaltet.
set -eu -o pipefail
export DEBIAN_FRONTEND=noninteractive LC_ALL=C

SRC=/tmp/cubepi-image
USER_NAME=cube75
HOME_DIR=/home/$USER_NAME
PROJ=$HOME_DIR/pitest
RGB=$HOME_DIR/rpi-rgb-led-matrix
RGB_REF=${RGB_MATRIX_REF:-master}
BOOT=/boot/firmware
log() { echo "=== provision: $*"; }

# Im chroot laeuft kein systemd: Pakete duerfen ihre Dienste nicht starten
printf '#!/bin/sh\nexit 101\n' >/usr/sbin/policy-rc.d
chmod +x /usr/sbin/policy-rc.d
trap 'rm -f /usr/sbin/policy-rc.d' EXIT

log "Pakete"
apt-get update
# build-essential/git/libegl-dev/libgles-dev: Bauen (auch das Firmware-Update baut auf dem Pi), curl/unzip: Update und Wetter,
# dnsmasq-base/iw/network-manager: WLAN und Hotspot, bluez/rfkill: Controller, avahi-daemon: Cube75.local, i2c-tools: Lagesensor pruefen
apt-get install -y --no-install-recommends \
  build-essential git curl ca-certificates unzip libegl-dev libgles-dev \
  network-manager dnsmasq-base iw wireless-regdb rfkill bluez avahi-daemon i2c-tools

log "Benutzer $USER_NAME"
if ! id "$USER_NAME" >/dev/null 2>&1; then
  if getent passwd 1000 >/dev/null; then
    # ein anderer Benutzer auf 1000 (z. B. 'pi'): umbenennen statt zweiten anzulegen
    OLD=$(getent passwd 1000 | cut -d: -f1)
    usermod -l "$USER_NAME" -d "$HOME_DIR" -m "$OLD" || usermod -l "$USER_NAME" "$OLD"
    groupmod -n "$USER_NAME" "$OLD" 2>/dev/null || true
  else
    useradd -m -s /bin/bash -U "$USER_NAME"
  fi
fi
for g in sudo adm dialout video audio input plugdev netdev gpio i2c spi render bluetooth; do
  getent group "$g" >/dev/null && usermod -aG "$g" "$USER_NAME" || true
done
# kein Kennwort (gesperrt): Anmeldung nur nach dem Erststart-Mechanismus (cube-config.txt, siehe image/README.md) oder per SSH-Schluessel
passwd -l "$USER_NAME" >/dev/null
# der Erststart-Assistent des Basis-Images (fragt Benutzer und Kennwort ab) ist nicht noetig, der Benutzer existiert
systemctl disable userconfig.service 2>/dev/null || true
systemctl enable getty@tty1.service 2>/dev/null || true
# cloud-init aus (spart beim Start rund 11 s, siehe README; es gibt nichts zu konfigurieren)
if [ -d /etc/cloud ]; then touch /etc/cloud/cloud-init.disabled; fi
# SSH: aus, bis der Nutzer es per cube-config.txt oder leerer Datei 'ssh' auf der Boot-Partition einschaltet
systemctl disable ssh.service 2>/dev/null || true

log "Rechnername Cube75, Zeitzone Europe/Berlin"
echo Cube75 >/etc/hostname
if grep -q '^127\.0\.1\.1' /etc/hosts; then sed -i 's/^127\.0\.1\.1.*/127.0.1.1\tCube75/' /etc/hosts; else printf '127.0.1.1\tCube75\n' >>/etc/hosts; fi
ln -sf /usr/share/zoneinfo/Europe/Berlin /etc/localtime
echo Europe/Berlin >/etc/timezone

log "Anzeige-Bibliothek rpi-rgb-led-matrix ($RGB_REF)"
git clone https://github.com/hzeller/rpi-rgb-led-matrix "$RGB"
git -C "$RGB" checkout "$RGB_REF"
git -C "$RGB" rev-parse HEAD >"$RGB/.cubepi-commit"
make -C "$RGB/lib" -j"$(nproc)"

log "Wuerfel-Software bauen"
[ -f "$PROJ/Makefile" ] || { echo "Software fehlt in $PROJ" >&2; exit 1; }
chown -R "$USER_NAME:$USER_NAME" "$HOME_DIR"
su "$USER_NAME" -c "make -C '$PROJ' -j'$(nproc)' RGB_LIB='$RGB'"
[ -x "$PROJ/pi_cube" ] || { echo "pi_cube wurde nicht gebaut" >&2; exit 1; }
cp "$SRC/git-commit" "$PROJ/.cubepi-image-commit"
chown -R "$USER_NAME:$USER_NAME" "$HOME_DIR"

log "Systemeinstellungen (README Abschnitt 1)"
# Die Tonausgabe des Pi belegt dieselben Pins/den PWM-Baustein wie die Anzeige
echo "blacklist snd_bcm2835" >/etc/modprobe.d/blacklist-rgb-matrix.conf
CFG=$BOOT/config.txt
[ -f "$CFG" ] || { echo "config.txt fehlt" >&2; exit 1; }
# Zeilen, die fehlen, kommen unter [all] ans Ende (sonst gehoeren sie zum letzten Abschnitt, z. B. [cm5])
ADDED=0
addcfg() {
  if [ "$ADDED" = 0 ]; then printf '\n[all]\n# CubePi75\n' >>"$CFG"; ADDED=1; fi
  echo "$1" >>"$CFG"
}
sed -i -E 's/^dtparam=audio=.*/dtparam=audio=off/' "$CFG"
grep -q '^dtparam=audio=off' "$CFG" || addcfg 'dtparam=audio=off'
# kein disable-bt (Bluetooth-Controller gehoert zum Wuerfel)
sed -i -E '/^dtoverlay=disable-bt/d' "$CFG"
# OpenGL-Weg (--gl) braucht vc4-kms-v3d (nicht fkms)
sed -i -E 's/^dtoverlay=vc4-fkms-v3d.*/dtoverlay=vc4-kms-v3d/' "$CFG"
grep -q '^dtoverlay=vc4-kms-v3d' "$CFG" || addcfg 'dtoverlay=vc4-kms-v3d'
# Lagesensor (MPU-6050) an I2C-Bus 0 (README Abschnitt Lagesensor)
grep -q '^dtparam=i2c_vc=on' "$CFG" || addcfg 'dtparam=i2c_vc=on'

CMD=$BOOT/cmdline.txt
LINE=$(tr -d '\n' <"$CMD")
# serielle Konsole aus (GPIO 15 ist die E-Leitung der Anzeige)
LINE=$(printf '%s' "$LINE" | sed -E 's/ ?console=(serial0|ttyAMA0|ttyS0),[0-9]+//g')
# Kern 3 gehoert der Anzeige
case " $LINE " in *" isolcpus="*) ;; *) LINE="$LINE isolcpus=3" ;; esac
# WLAN-Land (ohne Land bleibt das WLAN gesperrt oder eingeschraenkt); aenderbar ueber cube-config.txt (wlan_land=)
LINE=$(printf '%s' "$LINE" | sed -E 's/ ?cfg80211\.ieee80211_regdom=[A-Za-z0-9]+//g')
LINE="$LINE cfg80211.ieee80211_regdom=DE"
LINE=${LINE# }
printf '%s\n' "$LINE" >"$CMD"
echo "cmdline.txt: $LINE"
# Swap aus (spart Startzeit; das Firmware-Update wurde ohne Swap getestet, README Startzeit Punkt 3)
mkdir -p /etc/rpi/swap.conf.d
printf '[Main]\nMechanism=none\n' >/etc/rpi/swap.conf.d/99-none.conf

log "Dienste cube und cube-net (wie install_service.sh / install_net.sh)"
( cd "$PROJ" && sh ./install_service.sh --print ) >/etc/systemd/system/cube.service
grep -q "^ExecStart=$PROJ/pi_cube " /etc/systemd/system/cube.service || { echo "cube.service sieht falsch aus" >&2; cat /etc/systemd/system/cube.service >&2; exit 1; }
cat >/etc/systemd/system/cube-net.service <<UNITEOF
[Unit]
Description=Wuerfel: WLAN oder eigener Hotspot
After=NetworkManager.service cube-firstboot.service
Wants=NetworkManager.service

[Service]
Type=simple
ExecStart=$PROJ/cube-net.sh
Restart=on-failure
RestartSec=5

[Install]
WantedBy=multi-user.target
UNITEOF
install -m 755 "$SRC/cube-firstboot.sh" /usr/local/sbin/cube-firstboot
install -m 644 "$SRC/cube-firstboot.service" /etc/systemd/system/cube-firstboot.service
systemctl enable cube.service cube-net.service cube-firstboot.service
systemctl enable NetworkManager.service avahi-daemon.service bluetooth.service 2>/dev/null || true
# ohne Eintrag in cube-net.conf startet cube-net mit leerem Passwort; cube-firstboot legt die Datei beim ersten Start an

log "Aufraeumen"
apt-get clean
rm -rf /var/lib/apt/lists/* /var/cache/apt/* /tmp/* /root/.cache /var/log/*.log /var/log/apt/* 2>/dev/null || true
rm -f "$HOME_DIR/.bash_history" /root/.bash_history
log "fertig"
