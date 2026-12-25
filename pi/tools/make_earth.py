#!/usr/bin/env python3
# Erzeugt anim/earth_data.h: Land/Meer-Maske der Erde, 256 x 128 Texel (gleichwinklig, Laenge -180..180, Breite 90..-90), 1 Bit je Texel.
# Quelle: Python-Paket global-land-mask (pip install global-land-mask), aus GLOBE-Daten. Aufruf: python3 tools/make_earth.py > anim/earth_data.h
import numpy as np
from global_land_mask import globe

W, H = 256, 128
lon = (np.arange(W) + 0.5) / W * 360.0 - 180.0
lat = 90.0 - (np.arange(H) + 0.5) / H * 180.0
LON, LAT = np.meshgrid(lon, lat)
land = globe.is_land(LAT, LON)
bits = np.packbits(land.reshape(-1).astype(np.uint8))  # MSB zuerst, Zeile fuer Zeile
print("// Land/Meer-Maske der Erde (256 x 128, gleichwinklig, 1 Bit je Texel, MSB zuerst, Zeile 0 = Nordpol). Erzeugt von tools/make_earth.py.")
print("#pragma once")
print("#include <cstdint>")
print("namespace cube {")
print("constexpr int kEarthW = %d, kEarthH = %d;" % (W, H))
print("static const uint8_t kEarthBits[%d] = {" % len(bits))
for i in range(0, len(bits), 24):
    print("    " + ", ".join("0x%02x" % b for b in bits[i:i + 24]) + ",")
print("};")
print("}  // namespace cube")
