import struct, sys, zlib, subprocess
d = subprocess.run(['xwd','-root','-silent'], capture_output=True, check=True).stdout
h = struct.unpack('>25I', d[:100])
size, w, ht, bpp, bpl, ncol = h[0], h[4], h[5], h[11], h[12], h[19]
n = bpp // 8                                    # 3 or 4 bytes per pixel, by server
off = size + ncol*12
raw = bytearray()
for y in range(ht):
    row = d[off+y*bpl: off+y*bpl+w*n]
    rgb = bytearray(w*3); rgb[0::3]=row[2::n]; rgb[1::3]=row[1::n]; rgb[2::3]=row[0::n]
    raw += b'\0' + rgb
c = lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
open(sys.argv[1],'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',w,ht,8,2,0,0,0))+c(b'IDAT',zlib.compress(bytes(raw)))+c(b'IEND',b''))
