import sys, zipfile
sys.path.insert(0, sys.argv[1])
import numpy as np, imgio
z = zipfile.ZipFile(sys.argv[2])

def stored(name):
    """devuelve RGBA tal como esta almacenado (sin des-premultiplicar)."""
    data = imgio.read_ccz(z.read('Payload/Forlorn.app/%s.pvr.ccz' % name))
    info = imgio.parse_pvr2(data); w, h, off, fmt = info['w'], info['h'], info['off'], info['fmt']
    if fmt == 'RGBA4444':
        v = np.frombuffer(data, '<u2', w * h, off).reshape(h, w)
        return np.dstack([((v >> 12) & 15) * 17, ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17]).astype(np.int32), fmt
    if fmt == 'RGBA8888':
        return np.frombuffer(data, np.uint8, w * h * 4, off).reshape(h, w, 4).astype(np.int32), fmt
    return imgio.decode_pvrtc4(data[off:], w, h).astype(np.int32), fmt

for n in ['lightSheet', 'FireflySheet', 'FireflySheet-hd', 'CommonSheet_01', 'particleImgSheet', 'MenuSheet', 'Witch_Sheet-hd', 'village_bg_01']:
    s, fmt = stored(n)
    a = s[..., 3]; m = s[..., :3].max(axis=-1)
    semi = (a > 0) & (a < 255)
    ratio = (m[semi] / a[semi]) if semi.any() else np.array([0.0])
    strict = ((m > a + 16 + 0.2 * a) & (a < 255)).sum()
    print('%-18s %-10s semitransp=%6d  mediana(max(rgb)/a)=%.2f  p95=%.2f  viol-estricta=%d (%.2f%% de semitransp)' % (
        n, fmt, semi.sum(), np.median(ratio), np.percentile(ratio, 95), strict, 100 * strict / max(1, semi.sum())))
