"""Fase 0b: ¿las texturas RGBA4444 son premultiplicadas? (solo lectura, solo stdlib)
Hipotesis de orden: uint16 little-endian con R=bits15-12, G=11-8, B=7-4, A=3-0 (GL_UNSIGNED_SHORT_4_4_4_4).
Si premultiplicado, ningun pixel debe tener R,G o B > A."""
import sys, os, struct, zlib, glob, collections

app = sys.argv[1]
names = sys.argv[2:]

def load_pvr2_rgba4444(path):
    raw = open(path, 'rb').read()
    assert raw[:4] == b'CCZ!'
    data = zlib.decompress(raw[16:])
    hs, h, w, mips, fl, dl, bpp, rm, gm, bm, am, tag, ns = struct.unpack('<IIIIIIIIIII4sI', data[:52])
    assert tag == b'PVR!' and (fl & 0xFF) == 0x10, (fl & 0xFF)
    return w, h, hs, data

for n in names:
    p = os.path.join(app, n)
    w, h, hs, data = load_pvr2_rgba4444(p)
    px = struct.unpack('<%dH' % (w * h), data[hs:hs + w * h * 2])
    tot = opaque = trans = viol = viol_alt = 0
    for v in px:
        r, g, b, a = (v >> 12) & 15, (v >> 8) & 15, (v >> 4) & 15, v & 15
        tot += 1
        if a == 15: opaque += 1
        elif a == 0: trans += 1
        if max(r, g, b) > a: viol += 1
        # orden alternativo: A en nibble alto
        a2, r2, g2, b2 = (v >> 12) & 15, (v >> 8) & 15, (v >> 4) & 15, v & 15
        if max(r2, g2, b2) > a2: viol_alt += 1
    semi = tot - opaque - trans
    print('%-40s %dx%d opaco=%.1f%% transp=%.1f%% semitransp=%.1f%%  viol(A=low)=%.3f%%  viol(A=high)=%.3f%%' % (
        os.path.basename(p), w, h, 100*opaque/tot, 100*trans/tot, 100*semi/tot, 100*viol/tot, 100*viol_alt/tot))
