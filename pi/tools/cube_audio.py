#!/usr/bin/env python3
"""Schickt den Ton, der gerade aus den Windows-Lautsprechern kommt, per UDP an den LED-Wuerfel (pi_cube --audio-udp 9876).

Aufruf:   py cube_audio.py                      (Wuerfel = Cube75.local, Port 9876)
          py cube_audio.py --host 192.168.178.59
          py cube_audio.py --test               (Testton mit Takt, ohne Aufnahme: prueft nur die Verbindung)
          py cube_audio.py --list               (zeigt die gefundenen Ausgabegeraete)
Einmalig: py -m pip install pyaudiowpatch numpy

Aufgenommen wird, was der Standard-Lautsprecher abspielt (WASAPI-Loopback). Die Lautstaerke des Rechners ist egal, die Analyse regelt nach.
Paketformat: "AUD1" + int16 little-endian, 16 kHz, mono, 320 Samples (20 ms) je Paket.
"""
import argparse
import socket
import sys
import time

import numpy as np

RATE = 16000
PKT = 320


class Resampler:
    """Wandelt Mono-Float-Samples von sr_in auf 16 kHz (Tiefpass 7 kHz gegen Spiegelfrequenzen, dann lineare Interpolation), blockweise."""

    def __init__(self, sr_in, sr_out=RATE):
        self.step = sr_in / float(sr_out)
        if sr_in > sr_out:
            n = np.arange(-64, 65)
            h = np.sinc(2.0 * 7000.0 / sr_in * n) * np.hanning(len(n))
            self.h = (h / h.sum()).astype(np.float32)
        else:
            self.h = None
        self.tail = np.zeros(0 if self.h is None else len(self.h) - 1, dtype=np.float32)
        self.carry = np.float32(0.0)
        self.pos = 0.0

    def process(self, x):
        x = np.asarray(x, dtype=np.float32)
        if self.h is not None:
            buf = np.concatenate([self.tail, x])
            y = np.convolve(buf, self.h, mode="valid")
            self.tail = buf[-(len(self.h) - 1):]
        else:
            y = x
        ys = np.concatenate([[self.carry], y]).astype(np.float32)
        n = len(ys)
        idx = np.arange(self.pos, n - 1, self.step)
        out = np.interp(idx, np.arange(n), ys).astype(np.float32)
        self.pos = (idx[-1] + self.step - (n - 1)) if len(idx) else (self.pos - (n - 1))
        self.carry = ys[-1]
        return out


class Sender:
    def __init__(self, host, port):
        self.addr = (socket.gethostbyname(host), port)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.buf = np.zeros(0, dtype=np.float32)
        self.sent = 0

    def push(self, samples):
        self.buf = np.concatenate([self.buf, samples])
        while len(self.buf) >= PKT:
            blk, self.buf = self.buf[:PKT], self.buf[PKT:]
            pcm = np.clip(blk * 32767.0, -32768, 32767).astype("<i2")
            self.sock.sendto(b"AUD1" + pcm.tobytes(), self.addr)
            self.sent += 1


def run_test(snd):
    """Synthetischer Takt (Bassdrum 120 BPM + Hi-Hat), nur zum Pruefen der Verbindung."""
    print("Testton laeuft (Strg+C beendet). Der Wuerfel sollte 'empfaengt Ton' melden.")
    t = 0
    nxt = time.perf_counter()
    while True:
        i = np.arange(PKT) + t
        beat = (i % 8000) / 16000.0  # 0,5 s je Schlag
        kick = np.sin(2 * np.pi * (55 + 120 * np.exp(-beat * 25)) * beat) * np.exp(-beat * 9)
        hat = (np.random.rand(PKT) - 0.5) * np.exp(-((i + 4000) % 8000) / 16000.0 * 40) * 0.4
        snd.push((0.6 * kick + hat).astype(np.float32))
        t += PKT
        nxt += PKT / float(RATE)
        d = nxt - time.perf_counter()
        if d > 0:
            time.sleep(d)


def find_loopback(p, pa):
    api = p.get_host_api_info_by_type(pa.paWASAPI)
    spk = p.get_device_info_by_index(api["defaultOutputDevice"])
    if not spk.get("isLoopbackDevice"):
        for lb in p.get_loopback_device_info_generator():
            if spk["name"] in lb["name"]:
                return lb
        raise RuntimeError("Kein Loopback-Geraet fuer '%s' gefunden" % spk["name"])
    return spk


def run_capture(snd, device_name=None):
    import pyaudiowpatch as pa

    with pa.PyAudio() as p:
        if device_name:
            dev = next((d for d in p.get_loopback_device_info_generator() if device_name.lower() in d["name"].lower()), None)
            if dev is None:
                raise RuntimeError("Geraet '%s' nicht gefunden (siehe --list)" % device_name)
        else:
            dev = find_loopback(p, pa)
        ch = int(dev["maxInputChannels"])
        sr = int(dev["defaultSampleRate"])
        print("Nehme auf: %s (%d Kanaele, %d Hz) -> %s:%d" % (dev["name"], ch, sr, snd.addr[0], snd.addr[1]))
        print("Strg+C beendet. Wenn nichts abgespielt wird, kommen keine Daten (der Wuerfel wird dann ruhig).")
        rs = Resampler(sr)

        def cb(data, frames, tinfo, status):
            x = np.frombuffer(data, dtype="<i2").astype(np.float32) / 32768.0
            if ch > 1:
                x = x.reshape(-1, ch).mean(axis=1)
            snd.push(rs.process(x))
            return (None, pa.paContinue)

        st = p.open(format=pa.paInt16, channels=ch, rate=sr, input=True, input_device_index=dev["index"], frames_per_buffer=sr // 50, stream_callback=cb)
        last = 0
        try:
            while st.is_active():
                time.sleep(2.0)
                if snd.sent != last:
                    print("  gesendet: %d Pakete" % snd.sent)
                    last = snd.sent
        finally:
            st.stop_stream()
            st.close()


def list_devices():
    import pyaudiowpatch as pa

    with pa.PyAudio() as p:
        for d in p.get_loopback_device_info_generator():
            print("%2d  %s  (%d Kanaele, %d Hz)" % (d["index"], d["name"], d["maxInputChannels"], d["defaultSampleRate"]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default="Cube75.local", help="Name oder IP des Wuerfels (Standard Cube75.local)")
    ap.add_argument("--port", type=int, default=9876)
    ap.add_argument("--device", help="Teil des Namens eines Loopback-Geraets (siehe --list); Standard: Standard-Lautsprecher")
    ap.add_argument("--test", action="store_true", help="Testton statt Aufnahme")
    ap.add_argument("--list", action="store_true", help="Geraete anzeigen und beenden")
    a = ap.parse_args()
    if a.list:
        list_devices()
        return 0
    try:
        snd = Sender(a.host, a.port)
    except OSError as e:
        print("Wuerfel '%s' nicht gefunden: %s (statt des Namens die IP angeben: --host 192.168.x.x)" % (a.host, e))
        return 1
    try:
        run_test(snd) if a.test else run_capture(snd, a.device)
    except KeyboardInterrupt:
        print("\nBeendet.")
    except ImportError:
        print("Fehlt: py -m pip install pyaudiowpatch numpy")
        return 1
    except Exception as e:  # noqa: BLE001
        print("Fehler:", e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
