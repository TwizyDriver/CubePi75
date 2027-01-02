#!/bin/bash
# Baut das fertige CubePi75-Image (Raspberry Pi OS Lite 64 bit + Wuerfel-Software, alles schon gebaut und eingerichtet).
# Nicht fuer Nutzer gedacht: laeuft in GitHub Actions (.github/workflows/image.yml) auf einem arm64-Linux (ubuntu-24.04-arm) als root.
#
#   sudo image/build-image.sh <raspios-lite-arm64.img.xz> <ausgabe.img.xz>
#
# Ablauf: Basis-Image entpacken und um GROW_MB vergroessern, als Loop-Geraet einhaengen, die Software (git archive von pi/) hineinkopieren,
# per chroot provision.sh ausfuehren (Pakete, rpi-rgb-led-matrix, Bauen, Dienste, Systemeinstellungen), freien Platz mit Nullen fuellen,
# aushaengen, mit xz packen, SHA256 schreiben. Weil Host und Image beide arm64 sind, braucht es keine Emulation.
# Umgebung: RGB_MATRIX_REF (Git-Stand der Anzeige-Bibliothek, Standard master), GROW_MB (Standard 2048), WORK (Arbeitsordner).
set -euo pipefail

die() { echo "FEHLER: $*" >&2; exit 1; }
BASE_XZ=${1:-}
OUT=${2:-}
[ -n "$BASE_XZ" ] && [ -n "$OUT" ] || die "Aufruf: build-image.sh <raspios-lite-arm64.img.xz> <ausgabe.img.xz>"
[ -r "$BASE_XZ" ] || die "Basis-Image nicht lesbar: $BASE_XZ"
[ "$(id -u)" = 0 ] || die "muss als root laufen (sudo)"
[ "$(uname -m)" = aarch64 ] || die "braucht ein arm64-Linux (ohne Emulation), gefunden: $(uname -m)"
for t in xz parted losetup e2fsck resize2fs mount chroot sha256sum git tar; do
  command -v "$t" >/dev/null || die "Programm fehlt: $t"
done

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
REPO=$(dirname "$HERE")
WORK=${WORK:-/tmp/cubepi-image}
GROW_MB=${GROW_MB:-2048}
RGB_MATRIX_REF=${RGB_MATRIX_REF:-master}
case "$OUT" in /*) ;; *) OUT="$(pwd -P)/$OUT" ;; esac
IMG=$WORK/cubepi75.img
ROOT=$WORK/root
LOOP=""

cleanup() {
  set +e
  for m in dev/pts dev proc sys; do mountpoint -q "$ROOT/$m" && umount -l "$ROOT/$m"; done
  mountpoint -q "$ROOT/boot/firmware" && umount "$ROOT/boot/firmware"
  mountpoint -q "$ROOT" && umount "$ROOT"
  [ -n "$LOOP" ] && losetup -d "$LOOP"
}
trap cleanup EXIT

echo "== Vorbereiten"
rm -rf "$WORK"; mkdir -p "$ROOT"
echo "Basis: $BASE_XZ"
xz -dc "$BASE_XZ" >"$IMG"
truncate -s "+${GROW_MB}M" "$IMG"
parted -s "$IMG" resizepart 2 100%
LOOP=$(losetup --find --show --partscan "$IMG")
udevadm settle 2>/dev/null || true
[ -b "${LOOP}p1" ] && [ -b "${LOOP}p2" ] || die "Partitionen ${LOOP}p1/p2 fehlen (Loop-Geraet ohne Partitionen?)"
rc=0; e2fsck -fy "${LOOP}p2" || rc=$?
[ "$rc" -le 1 ] || die "e2fsck meldet Fehler (Code $rc)"
resize2fs "${LOOP}p2"
mount "${LOOP}p2" "$ROOT"
[ -d "$ROOT/boot/firmware" ] || die "/boot/firmware fehlt im Basis-Image (zu altes Raspberry Pi OS?)"
mount "${LOOP}p1" "$ROOT/boot/firmware"
[ -f "$ROOT/boot/firmware/cmdline.txt" ] || die "cmdline.txt fehlt auf der Boot-Partition"
echo "Basis-System: $(grep -m1 PRETTY_NAME "$ROOT/etc/os-release")"
grep -q '^ID=debian' "$ROOT/etc/os-release" || die "Basis ist kein Debian/Raspberry Pi OS"
[ -x "$ROOT/bin/bash" ] && file_arch=$(od -An -tx1 -j18 -N1 "$ROOT/bin/bash" | tr -d ' ') || true
[ "${file_arch:-}" = b7 ] || die "Basis-Image ist nicht arm64 (64 bit)"

echo "== Software hineinkopieren"
mkdir -p "$ROOT/home/cube75/pitest" "$ROOT/tmp/cubepi-image"
git -c safe.directory="$REPO" -C "$REPO" archive --format=tar HEAD:pi | tar -x -C "$ROOT/home/cube75/pitest"
cp "$HERE/provision.sh" "$HERE/cube-firstboot.sh" "$HERE/cube-firstboot.service" "$ROOT/tmp/cubepi-image/"
git -c safe.directory="$REPO" -C "$REPO" rev-parse HEAD >"$ROOT/tmp/cubepi-image/git-commit"

echo "== chroot vorbereiten"
mount -t proc proc "$ROOT/proc"
mount -t sysfs sys "$ROOT/sys"
mount --bind /dev "$ROOT/dev"
mount --bind /dev/pts "$ROOT/dev/pts"
# DNS im chroot: die Datei des Images ist meist ein Link auf NetworkManager; fuer den Bau die des Hosts, danach wieder zurueck
[ -e "$ROOT/etc/resolv.conf" ] || [ -L "$ROOT/etc/resolv.conf" ] && mv "$ROOT/etc/resolv.conf" "$ROOT/etc/resolv.conf.cubepi-orig"
cp -L /etc/resolv.conf "$ROOT/etc/resolv.conf"

echo "== provision.sh im Image"
chroot "$ROOT" /usr/bin/env RGB_MATRIX_REF="$RGB_MATRIX_REF" /bin/bash /tmp/cubepi-image/provision.sh

echo "== Aufraeumen"
rm -f "$ROOT/etc/resolv.conf"
[ -e "$ROOT/etc/resolv.conf.cubepi-orig" ] || [ -L "$ROOT/etc/resolv.conf.cubepi-orig" ] && mv "$ROOT/etc/resolv.conf.cubepi-orig" "$ROOT/etc/resolv.conf"
rm -rf "$ROOT/tmp/cubepi-image"
for m in dev/pts dev proc sys; do umount -l "$ROOT/$m"; done
# freien Platz mit Nullen fuellen, damit xz das Image klein packt
dd if=/dev/zero of="$ROOT/zero.fill" bs=4M status=none 2>/dev/null || true
sync; rm -f "$ROOT/zero.fill"; sync
umount "$ROOT/boot/firmware"
umount "$ROOT"
rc=0; e2fsck -fy "${LOOP}p2" || rc=$?
[ "$rc" -le 1 ] || die "e2fsck nach dem Bau meldet Fehler (Code $rc)"
losetup -d "$LOOP"; LOOP=""

echo "== Packen"
mkdir -p "$(dirname "$OUT")"
xz -T0 -9 -c "$IMG" >"$OUT"
( cd "$(dirname "$OUT")" && sha256sum "$(basename "$OUT")" >"$(basename "$OUT").sha256" )
ls -l "$OUT" "$OUT.sha256"
rm -rf "$WORK"
echo "Fertig: $OUT"
