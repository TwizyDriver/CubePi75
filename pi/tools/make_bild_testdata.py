#!/usr/bin/env python3
# Erzeugt test_bild_data.h: kleine GIFs fuer test_bild.cpp (Pillow). Aufruf: python3 tools/make_bild_testdata.py > test_bild_data.h
import io, sys
from PIL import Image

def gif_bytes(frames, **kw):
    b = io.BytesIO()
    frames[0].save(b, format="GIF", save_all=True, append_images=frames[1:], **kw)
    return b.getvalue()

def arr(name, data):
    s = "static const unsigned char %s[] = {" % name
    s += ",".join(str(x) for x in data)
    return s + "};\nstatic const unsigned %s_len = %d;\n" % (name, len(data))

PAL = [0,0,0, 255,0,0, 0,255,0, 0,0,255, 255,255,0, 255,255,255] + [0]*(256*3-18)

def pimg(w, h, fn):
    im = Image.new("P", (w, h))
    im.putpalette(PAL)
    px = im.load()
    for y in range(h):
        for x in range(w):
            px[x, y] = fn(x, y)
    return im

out = ["// erzeugt von tools/make_bild_testdata.py\n"]
# 1) Standbild 32x40 (Pillow schreibt ab 16 Pixel Hoehe mit Interlace): links rot, rechts blau, obere Zeilen gelb
im1 = pimg(32, 40, lambda x, y: 4 if y < 5 else (1 if x < 16 else 3))
out.append(arr("kGifStill", gif_bytes([im1])))
# 2) Animation 16x16, 3 Bilder: rot 50 ms, gruen 100 ms, blau 150 ms
fr = [pimg(16, 16, lambda x, y, c=c: c) for c in (1, 2, 3)]
out.append(arr("kGifAnim", gif_bytes(fr, duration=[50, 100, 150], loop=0, disposal=1)))
# 3) Transparenz + Entsorgung 2: Bild 1 ganz rot, Bild 2 nur linke Haelfte gruen auf transparentem Rest, danach Bereich geloescht
f1 = pimg(20, 20, lambda x, y: 1)
f2 = pimg(20, 20, lambda x, y: 2 if x < 10 else 0)
out.append(arr("kGifTrans", gif_bytes([f1, f2], duration=[100, 100], loop=0, disposal=2, transparency=0)))
sys.stdout.write("".join(out))
