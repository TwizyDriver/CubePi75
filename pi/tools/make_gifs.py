#!/usr/bin/env python3
# Baut die Animations-GIFs fuer docs/gifs/ und die Galerie docs/GALERIE.md.
#   cd pi && g++ -std=c++17 -O2 -Ianim -I. tools/gifgen.cpp $(ls anim/*.cpp) -lpthread -o gifgen
#   python3 tools/make_gifs.py ./gifgen ../docs/gifs [name ...]
# Ohne Namen: alle Animationen aus der Liste unten. Die GIFs zeigen zwei Ansichten des virtuellen Wuerfels (Simulation, kein Foto);
# Ton, Energie, Uhr, Wetter, Messwerte und Sport kommen aus den Simulatoren des Projekts.
import os, subprocess, sys, tempfile, shutil
from PIL import Image

# (Name, Anzeigename, Gruppe, Einlaufzeit in s) -- die Einlaufzeit laesst langsame Animationen erst entstehen
ANIMS = [
 ("zufallsfarben","Zufallsfarben","Farben und Muster",2),("muster","Muster","Farben und Muster",6),("seifenblase","Seifenblase","Farben und Muster",6),
 ("marmor","Marmor","Farben und Muster",6),("kaleidoskop","Kaleidoskop","Farben und Muster",6),("moire","Moiré","Farben und Muster",6),
 ("chladni","Chladni","Farben und Muster",6),("buntglas","Buntglas","Farben und Muster",6),("spirograph","Spirograph","Farben und Muster",8),
 ("attraktor","Attraktor","Farben und Muster",8),("rauch","Rauch","Farben und Muster",8),("stroemung","Strömung","Farben und Muster",8),
 ("wellen","Wellen","Farben und Muster",6),("tesserakt","Tesserakt","Farben und Muster",4),("zauberwuerfel","Zauberwürfel","Farben und Muster",3),
 ("zyklisch","Zyklische Zellen","Selbstorganisation",12),("gehirn","Gehirn","Selbstorganisation",12),("hodgepodge","Hodgepodge","Selbstorganisation",12),
 ("physarum","Physarum","Selbstorganisation",14),("lenia","Lenia","Selbstorganisation",14),("kuramoto","Kuramoto","Selbstorganisation",12),
 ("korallen","Korallen","Selbstorganisation",14),("reaktion","Reaktion-Diffusion","Selbstorganisation",14),("leben","Spiel des Lebens","Selbstorganisation",8),
 ("ameise","Ameise","Selbstorganisation",10),("lorenz","Lorenz","Selbstorganisation",10),("voronoi","Voronoi","Selbstorganisation",8),
 ("sand","Sand","Physik",8),("sandflach","Sand flach","Physik",8),("sandhaufen","Sandhaufen","Physik",10),("murmeln","Murmeln","Physik",6),
 ("flummis","Flummis","Physik",6),("wasser","Wasser","Physik",6),("regen","Regen","Natur und Wetter",6),("schnee","Schnee","Natur und Wetter",6),
 ("feuer","Feuer","Natur und Wetter",6),("blitze","Blitze","Natur und Wetter",6),("aurora","Aurora","Natur und Wetter",6),
 ("gluehwuermchen","Glühwürmchen","Natur und Wetter",6),("feuerwerk","Feuerwerk","Natur und Wetter",6),("schlange","Schlange","Spiele und Tiere",6),
 ("schwarm","Schwarm","Spiele und Tiere",6),("tron","Tron","Spiele und Tiere",6),("pacman","Pacman","Spiele und Tiere",6),
 ("pacmanunten","Pacman unten","Spiele und Tiere",6),("pacman6","Pacman alle Seiten","Spiele und Tiere",6),("auge","Auge","Spiele und Tiere",6),
 ("galaxie","Galaxie","Weltraum",6),("sterne","Sterne","Weltraum",6),("sternenstaub","Sternenstaub","Weltraum",12),("sternschnuppen","Sternschnuppen","Weltraum",6),
 ("planet","Planet","Weltraum",6),("schwarzesloch","Schwarzes Loch","Weltraum",6),("supernova","Supernova","Weltraum",9),
 ("hologramm","Hologramm","Hologramme",4),("holoformen","Holo-Formen","Hologramme",4),("holoraster","Holo-Raster","Hologramme",4),
 ("plasmakugel","Plasmakugel","Hologramme",4),("reaktorkern","Reaktorkern","Hologramme",5),("glasfaser","Glasfaser","Hologramme",5),
 ("schaltkreis","Schaltkreis","Hologramme",8),("musik","Musik","Musik",3),("musikkreis","Musikkreis","Musik",3),("musikschock","Schockwelle","Musik",3),("musikfall","Wasserfall","Musik",5),
 ("musikfluessig","Flüssigkeit","Musik",4),("musikwarp","Sternenflug","Musik",3),("musikmandala","Mandala","Musik",3),("musikfeuerwerk","Musik-Feuerwerk","Musik",3),
 ("musikbass","Bassdrum","Musik",3),("musikplasma","Audio-Plasma","Musik",3),("musikleben","Musik-Leben","Musik",4),("musikwelle","Oszilloskop","Musik",3),
 ("lichterkette","Lichterkette","Licht",4),("zuckerstange","Zuckerstange","Licht",4),("digitaluhr","Digitaluhr","Anzeigen",2),
 ("ringuhr","Ringuhr","Anzeigen",2),("wetter","Wetter","Anzeigen",3),("messwerte","Messwerte","Anzeigen",3),("energie","Energie","Anzeigen",8),
 ("stadion","Stadion","Anzeigen",12),("startlogo","Startlogo","Anzeigen",4),
]

def build(gifgen, name, warm, outdir, frames=36, step=80, size=240, fname=None):
    tmp = tempfile.mkdtemp(prefix="gg_")
    try:
        subprocess.run([gifgen, name, str(frames), str(step), str(warm), tmp, str(size)], check=True)
        ims = [Image.open(os.path.join(tmp, f)).convert("RGB") for f in sorted(os.listdir(tmp))]
        # eine gemeinsame Palette aus mehreren Bildern, damit die Farben beim Abspielen nicht flackern
        w, h = ims[0].size
        sheet = Image.new("RGB", (w, h * 4))
        for i, k in enumerate((0, len(ims) // 3, 2 * len(ims) // 3, len(ims) - 1)): sheet.paste(ims[k], (0, i * h))
        pal = sheet.quantize(colors=64, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        q = [im.quantize(palette=pal, dither=Image.Dither.NONE) for im in ims]
        path = os.path.join(outdir, fname or ("anim-%s.gif" % name))
        q[0].save(path, save_all=True, append_images=q[1:], duration=step, loop=0, optimize=True, disposal=1)
        return os.path.getsize(path)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

# Bewegungen fuer eigene Bilder: (Effekt-Nr., Dateiname, Anzeigename, Laenge eines Durchlaufs in s)
# gezeigt wird ein selbst gezeichnetes Emblem (Stern im Ring), Darstellung "Jede Seite"; aufrufen mit:  make_gifs.py ./gifgen ../docs/gifs bewegung
MOTIONS = [(1, "drehen", "Drehen", 6.98), (2, "wippen", "Wippen", 11.0), (3, "staub", "Staub", 11.0), (4, "explosion", "Explosion", 7.7),
           (5, "wirbel", "Wirbel", 7.8), (6, "glitch", "Glitch", 7.1), (7, "wellen", "Wellen", 9.0), (8, "pulsieren", "Pulsieren", 8.4), (9, "glanz", "Glanz", 8.4)]

def build_motions(gifgen, outdir):
    total = 0
    step = 112   # ms je GIF-Bild (Vielfaches von 16)
    for mv, fn, title, length in MOTIONS:
        frames = int(round(length * 1000 / step))
        sz = build(gifgen, "bild:2:%d" % mv, 0, outdir, frames=frames, step=step, size=200, fname="bewegung-%s.gif" % fn)
        total += sz
        print("bewegung-%-12s %7d KB (%d Bilder)" % (fn, sz // 1024, frames), flush=True)
    return total

def main():
    gifgen, outdir = sys.argv[1], sys.argv[2]
    only = set(sys.argv[3:])
    os.makedirs(outdir, exist_ok=True)
    if only == {"bewegung"}:
        print("zusammen %.1f MB" % (build_motions(gifgen, outdir) / 1e6))
        return
    total = 0
    for name, title, grp, warm in ANIMS:
        if only and name not in only: continue
        sz = build(gifgen, name, warm, outdir)
        total += sz
        print("%-16s %7d KB" % (name, sz // 1024), flush=True)
    print("zusammen %.1f MB" % (total / 1e6))

if __name__ == "__main__":
    main()
