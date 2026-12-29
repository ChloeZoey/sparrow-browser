"""cap.py WINDOWID OUTPREFIX: the window's own contents, and the screen cropped to its area."""
import struct, sys, zlib, subprocess, re
def dump(args):
    d = subprocess.run(['xwd', '-silent', *args], capture_output=True, check=True).stdout
    h = struct.unpack('>25I', d[:100]); size, w, ht, bpp, bpl, ncol = h[0], h[4], h[5], h[11], h[12], h[19]
    return d, size + ncol*12, w, ht, bpp // 8, bpl
def png(path, data, x0, y0, w, ht):
    d, off, W, H, n, bpl = data; raw = bytearray()
    w, ht = min(w, W - x0), min(ht, H - y0)
    for y in range(y0, y0 + ht):
        row = d[off+y*bpl+x0*n: off+y*bpl+(x0+w)*n]; rgb = bytearray(w*3)
        rgb[0::3] = row[2::n]; rgb[1::3] = row[1::n]; rgb[2::3] = row[0::n]; raw += b'\0' + rgb
    c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t+b))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, ht, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(bytes(raw))) + c(b'IEND', b''))
    # share of the page area (below the bars) that is not plain white
    body = [raw[(y*(w*3+1))+1 + x*3: (y*(w*3+1))+1 + x*3 + 3] for y in range(100, ht-10, 9) for x in range(10, w-10, 9)]
    return round(100 * sum(sum(p) < 740 for p in body) / max(1, len(body)), 1)
wid, out = sys.argv[1], sys.argv[2]
info = subprocess.run(['xwininfo', '-id', wid], capture_output=True, text=True).stdout
v = lambda k: int(re.search(k + r':\s+(-?\d+)', info)[1])
w, h, x, y = v('Width'), v('Height'), v('Absolute upper-left X'), v('Absolute upper-left Y')
a = dump(['-id', wid]); print('window capture: %s%% of the page area not white' % png(out + '-win.png', a, 0, 0, w, h))
b = dump(['-root']); print('on screen     : %s%% of the page area not white' % png(out + '-scr.png', b, max(0, x), max(0, y), w, h))
