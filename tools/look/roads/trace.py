#!/usr/bin/env python3
# A picture of wb_road_scene --trace's CSV: road centre lines (grey, motorways darker) and the buses' bodies
# over time (dots, coloured by bus; reversing in red), cropped to a window in metres, as a PNG (no libraries).
#   trace.py trace.csv out.png [x0 y0 x1 y1] [px_per_m]
import struct, sys, zlib

def png(path, w, h, px):
    raw = b''.join(b'\x00' + bytes(px[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))

src, out = sys.argv[1], sys.argv[2]
x0, y0, x1, y1 = (float(v) for v in sys.argv[3:7]) if len(sys.argv) >= 7 else (0, 0, 1600, 800)
k = float(sys.argv[7]) if len(sys.argv) >= 8 else 1.0
W, H = int((x1 - x0) * k), int((y1 - y0) * k)
px = bytearray([250, 250, 246] * (W * H))
def put(x, y, c, r=0):
    X, Y = int((x - x0) * k), int((y1 - y) * k)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if 0 <= X + dx < W and 0 <= Y + dy < H:
                i = ((Y + dy) * W + X + dx) * 3
                px[i:i + 3] = bytes(c)
lines = {}
cars = []
for row in open(src):
    f = row.strip().split(',')
    if f[0] == 'line': lines.setdefault(int(f[1]), []).append((float(f[2]), float(f[3]), int(f[4])))
    elif f[0] == 'car': cars.append((int(f[1]), float(f[2]), float(f[3]), int(f[6])))
for pts in lines.values():
    for (ax, ay, c), (bx, by, _) in zip(pts, pts[1:]):
        n = max(1, int(max(abs(bx - ax), abs(by - ay)) * k * 2))
        col = (90, 90, 100) if c == 5 else (175, 175, 180)
        for i in range(n + 1):
            put(ax + (bx - ax) * i / n, ay + (by - ay) * i / n, col, 1 if c == 5 else 0)
pal = [(30, 110, 200), (220, 140, 20), (40, 160, 70), (150, 60, 170), (20, 160, 170), (180, 120, 60), (90, 90, 220), (200, 60, 120), (100, 150, 30)]
for vid, x, y, rev in cars:
    put(x, y, (220, 30, 30) if rev else pal[vid % len(pal)])
png(out, W, H, px)
print('wrote', out, W, 'x', H)
