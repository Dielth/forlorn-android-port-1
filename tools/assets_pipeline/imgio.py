"""Decodificadores de imagen para el pipeline Forlorn (numpy). Sin codigo de terceros.

- CgBI (PNG de Apple) -> RGBA recto
- .pvr.ccz -> PVR v2 -> RGBA (RGBA4444, RGBA8888, PVRTC 4bpp)
- des-premultiplicado con LUT
"""
import struct
import zlib

import numpy as np

# ------------------------------------------------------------------ alfa
def _lut_unpremult(levels):
    """lut[c, a] = round(c*255/a) recortado a 255 (c y a en 0..levels-1 sobre su propia escala)."""
    top = levels - 1
    lut = np.zeros((levels, levels), np.uint8)
    for a in range(1, levels):
        c = np.arange(levels, dtype=np.int64)
        lut[:, a] = np.minimum(255, (c * 255 + a // 2) // a) if top == 255 else \
            np.minimum(255, (c * 255 + a // 2) // a)
    return lut


LUT4 = _lut_unpremult(16)    # c4,a4 -> c8
LUT8 = _lut_unpremult(256)   # c8,a8 -> c8


def unpremultiply8(rgba):
    """rgba uint8 HxWx4 premultiplicado -> recto. a=0 -> rgb=0."""
    a = rgba[..., 3]
    out = rgba.copy()
    for i in range(3):
        out[..., i] = LUT8[rgba[..., i], a]
    return out


def premult_violation_ratio(rgba):
    """Fraccion de pixeles con max(R,G,B) > A. ~0 => la imagen esta premultiplicada."""
    a = rgba[..., 3]
    return float((rgba[..., :3].max(axis=-1) > a).mean())


def classify_premult(rgba):
    """(premultiplicado?, fraccion_estricta). Robusto al ruido de compresion con perdida (PVRTC).

    Sobre los pixeles semitransparentes cuenta los que violan c <= a por un margen claro
    (max(rgb) > a + 16 + 0.2*a). Una textura RECTA con brillos blancos da fracciones altas
    (cociente rgb/alfa >> 1); una premultiplicada da ~0 (hasta ~2 % por ruido PVRTC, medido en lightSheet).
    Umbral 10 %. Sin pixeles semitransparentes -> da igual, se asume premultiplicada.
    Limite conocido: una textura recta formada solo por colores oscuros no se distingue."""
    a = rgba[..., 3].astype(np.int32)
    m = rgba[..., :3].max(axis=-1).astype(np.int32)
    semi = (a > 0) & (a < 255)
    n = int(semi.sum())
    if n == 0:
        return True, 0.0
    strict = float(((m > a + 16 + 0.2 * a) & semi).sum()) / n
    return strict <= 0.10, strict


# ------------------------------------------------------------------ CgBI
def _unfilter(raw, w, h, bpp):
    stride = w * bpp
    out = np.zeros((h, stride), np.uint8)
    prev = np.zeros(stride, np.uint8)
    pos = 0
    for y in range(h):
        ft = raw[pos]
        row = np.frombuffer(raw, np.uint8, stride, pos + 1)
        pos += stride + 1
        if ft == 0:
            cur = row.copy()
        elif ft == 1:
            cur = row.reshape(w, bpp).cumsum(axis=0, dtype=np.uint8).reshape(-1)
        elif ft == 2:
            cur = (row + prev).astype(np.uint8)
        elif ft == 3:
            r = row.tolist(); p = prev.tolist(); c = [0] * stride
            for i in range(stride):
                left = c[i - bpp] if i >= bpp else 0
                c[i] = (r[i] + ((left + p[i]) >> 1)) & 255
            cur = np.array(c, np.uint8)
        elif ft == 4:
            r = row.tolist(); p = prev.tolist(); c = [0] * stride
            for i in range(stride):
                a = c[i - bpp] if i >= bpp else 0
                b = p[i]
                cc = p[i - bpp] if i >= bpp else 0
                pa = abs(b - cc); pb = abs(a - cc); pc = abs(a + b - 2 * cc)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else cc)
                c[i] = (r[i] + pr) & 255
            cur = np.array(c, np.uint8)
        else:
            raise ValueError('filtro PNG invalido %d' % ft)
        out[y] = cur
        prev = cur
    return out.reshape(h, w, bpp)


def is_cgbi(data):
    return data[:8] == b'\x89PNG\r\n\x1a\n' and data[12:16] == b'CgBI'


def decode_cgbi(data):
    """PNG CgBI -> (RGBA recto uint8 HxWx4). Soporta color type 6 y 2, 8 bits, sin entrelazado."""
    pos = 8
    idat = []
    w = h = bd = ct = il = None
    while pos < len(data):
        ln, tag = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + ln]
        if tag == b'IHDR':
            w, h, bd, ct, _, _, il = struct.unpack('>IIBBBBB', body)
        elif tag == b'IDAT':
            idat.append(body)
        elif tag == b'IEND':
            break
        pos += 12 + ln
    if bd != 8 or il not in (0, 1) or ct not in (2, 6):
        raise ValueError('CgBI no soportado: bd=%s ct=%s il=%s' % (bd, ct, il))
    raw = zlib.decompress(b''.join(idat), -15)   # deflate crudo
    bpp = 4 if ct == 6 else 3
    if il == 0:
        px = _unfilter(raw, w, h, bpp)
    else:                                          # Adam7
        px = np.zeros((h, w, bpp), np.uint8)
        pos = 0
        for xs, ys, dx, dy in ((0, 0, 8, 8), (4, 0, 8, 8), (0, 4, 4, 8), (2, 0, 4, 4),
                               (0, 2, 2, 4), (1, 0, 2, 2), (0, 1, 1, 2)):
            pw = (w - xs + dx - 1) // dx
            ph = (h - ys + dy - 1) // dy
            if pw <= 0 or ph <= 0:
                continue
            n = ph * (pw * bpp + 1)
            px[ys::dy, xs::dx] = _unfilter(raw[pos:pos + n], pw, ph, bpp)
            pos += n
    if ct == 6:
        rgba = px[..., [2, 1, 0, 3]]            # BGRA -> RGBA
        return unpremultiply8(np.ascontiguousarray(rgba))
    rgb = px[..., [2, 1, 0]]
    return np.dstack([rgb, np.full((h, w, 1), 255, np.uint8)])


# ------------------------------------------------------------------ PVR
PVR2_FORMATS = {0x10: 'RGBA4444', 0x11: 'RGBA5551', 0x12: 'RGBA8888', 0x13: 'RGB565',
                0x18: 'PVRTC_2bpp', 0x19: 'PVRTC_4bpp', 0x1A: 'BGRA8888', 0x1B: 'A8'}


def read_ccz(raw):
    if raw[:4] != b'CCZ!':
        raise ValueError('no es CCZ')
    ctype = struct.unpack('>H', raw[4:6])[0]
    if ctype != 0:
        raise ValueError('compresion CCZ %d no soportada' % ctype)
    data = zlib.decompress(raw[16:])
    if len(data) != struct.unpack('>I', raw[12:16])[0]:
        raise ValueError('longitud CCZ incoherente')
    return data


def parse_pvr2(data):
    hs, h, w, mips, fl, dl, bpp, rm, gm, bm, am, tag, ns = struct.unpack('<IIIIIIIIIII4sI', data[:52])
    if tag != b'PVR!':
        raise ValueError('cabecera PVR invalida')
    return dict(w=w, h=h, mips=mips, fmt=PVR2_FORMATS.get(fl & 0xFF, 'desconocido_%x' % (fl & 0xFF)),
                off=hs + 0, data_len=dl)


def decode_pvr_ccz(raw):
    """.pvr.ccz -> dict(rgba=uint8 HxWx4 *tal como esta almacenado*, premult=bool, fmt, w, h)

    rgba devuelve alfa RECTO. premult indica si el dato original venia premultiplicado
    (medido con premult_violation_ratio; umbral 0.05 %)."""
    data = read_ccz(raw)
    info = parse_pvr2(data)
    w, h, off, fmt = info['w'], info['h'], info['off'], info['fmt']
    n = w * h
    if fmt == 'RGBA4444':
        v = np.frombuffer(data, '<u2', n, off).reshape(h, w)
        r, g, b, a = ((v >> 12) & 15), ((v >> 8) & 15), ((v >> 4) & 15), (v & 15)
        stored = np.dstack([r * 17, g * 17, b * 17, a * 17]).astype(np.uint8)
        pm, viol = classify_premult(stored)
        if pm:
            straight = np.dstack([LUT4[r, a], LUT4[g, a], LUT4[b, a], (a * 17)]).astype(np.uint8)
        else:
            straight = stored
    elif fmt in ('RGBA8888', 'PVRTC_4bpp'):
        if fmt == 'RGBA8888':
            stored = np.frombuffer(data, np.uint8, n * 4, off).reshape(h, w, 4).copy()
        else:
            stored = decode_pvrtc4(data[off:], w, h)
        pm, viol = classify_premult(stored)
        straight = unpremultiply8(stored) if pm else stored
    else:
        raise ValueError('formato PVR no soportado: %s' % fmt)
    # si todo es opaco, premultiplicar o no es indiferente
    return dict(rgba=straight, premult=bool(pm), viol=viol, fmt=fmt, w=w, h=h)


# ------------------------------------------------------------------ PVRTC 4bpp
def _part1by1(n):
    n = n.astype(np.uint32) & 0xFFFF
    n = (n | (n << 8)) & 0x00FF00FF
    n = (n | (n << 4)) & 0x0F0F0F0F
    n = (n | (n << 2)) & 0x33333333
    n = (n | (n << 1)) & 0x55555555
    return n


def _e3(v): return ((v << 5) | (v << 2) | (v >> 1)).astype(np.int32)
def _e4(v): return (v * 17).astype(np.int32)
def _e5(v): return ((v << 3) | (v >> 2)).astype(np.int32)


def _unpack_color(c, is_a):
    c = c.astype(np.int32)
    opaque = (c & 0x8000) != 0
    r5 = (c >> 10) & 31
    g5 = (c >> 5) & 31
    if is_a:
        b4 = (c >> 1) & 15
        b5 = (b4 << 1) | (b4 >> 3)
        b3 = (c >> 1) & 7
        b4t = (b3 << 1) | (b3 >> 2)
    else:
        b5 = c & 31
        b4t = c & 15
    a3 = (c >> 12) & 7
    r4 = (c >> 8) & 15
    g4 = (c >> 4) & 15
    R = np.where(opaque, _e5(r5), _e4(r4))
    G = np.where(opaque, _e5(g5), _e4(g4))
    B = np.where(opaque, _e5(b5), _e4(b4t))
    A = np.where(opaque, 255, _e3(a3))
    return np.stack([R, G, B, A], axis=-1)       # (bh,bw,4) int32


def decode_pvrtc4(data, w, h):
    """PVRTC1 4bpp, imagen cuadrada potencia de 2. Bordes con 'clamp'."""
    if w != h or (w & (w - 1)):
        raise ValueError('PVRTC: solo cuadradas potencia de 2 (%dx%d)' % (w, h))
    bw = bh = w // 4
    n = bw * bh
    words = np.frombuffer(data, '<u8', n)
    by, bx = np.mgrid[0:bh, 0:bw]
    idx = (_part1by1(by) | (_part1by1(bx) << 1)).astype(np.int64)
    grid = words[idx]
    mod = (grid & 0xFFFFFFFF).astype(np.uint32)
    col = (grid >> 32).astype(np.uint32)
    mode = (col & 1).astype(np.int32)
    A = _unpack_color(col & 0xFFFF, True)
    B = _unpack_color(col >> 16, False)

    xs = np.arange(w)
    bm = (xs - 2) // 4
    bp = np.clip(bm + 1, 0, bw - 1)
    bm = np.clip(bm, 0, bw - 1)
    t8 = 2 * ((xs - 2) % 4) + 1                           # peso hacia bp, en octavos

    def up(img):
        v = img[bm] * (8 - t8)[:, None, None] + img[bp] * t8[:, None, None]       # (h,bw,4)
        return v[:, bm] * (8 - t8)[None, :, None] + v[:, bp] * t8[None, :, None]  # (h,w,4) x64

    Ah, Bh = up(A), up(B)
    ys, xs2 = np.mgrid[0:h, 0:w]
    shift = (2 * ((ys % 4) * 4 + (xs2 % 4))).astype(np.uint32)
    mv = ((mod[ys // 4, xs2 // 4] >> shift) & 3).astype(np.int32)
    md = mode[ys // 4, xs2 // 4]
    wt = np.where(md == 0, np.array([0, 3, 5, 8])[mv], np.array([0, 4, 4, 8])[mv])[..., None]
    out = (Ah * (8 - wt) + Bh * wt + 256) // 512
    out = np.clip(out, 0, 255)
    punch = (md == 1) & (mv == 2)
    out[..., 3] = np.where(punch, 0, out[..., 3])
    return out.astype(np.uint8)
