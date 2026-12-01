"""Fase 0: lee headers PVR dentro de .pvr.ccz (solo lectura, solo stdlib)."""
import sys, struct, zlib, os, glob, collections, json

V2 = {0x10:'RGBA4444',0x11:'RGBA5551',0x12:'RGBA8888',0x13:'RGB565',0x14:'RGB555',
      0x15:'RGB888',0x16:'I8',0x17:'AI88',0x18:'PVRTC_2bpp',0x19:'PVRTC_4bpp',
      0x1A:'BGRA8888',0x1B:'A8'}
V3 = {0:'PVRTC_2bpp_RGB',1:'PVRTC_2bpp_RGBA',2:'PVRTC_4bpp_RGB',3:'PVRTC_4bpp_RGBA',
      4:'PVRTC2_2bpp',5:'PVRTC2_4bpp',6:'ETC1',7:'DXT1',9:'DXT3',11:'DXT5',22:'ETC2_RGB',
      23:'ETC2_RGBA',24:'ETC2_RGB_A1'}

def parse(path):
    raw = open(path,'rb').read()
    if raw[:4] != b'CCZ!':
        return {'err':'no CCZ magic: %r' % raw[:4]}
    ctype, ver = struct.unpack('>HH', raw[4:8])
    ulen = struct.unpack('>I', raw[12:16])[0]
    if ctype != 0:
        return {'err':'ccz compression type %d' % ctype}
    data = zlib.decompress(raw[16:])
    r = {'ccz_ver':ver,'unc_len':ulen,'ok_len':len(data)==ulen}
    if data[:4] == b'PVR\x03':
        flags, pf, cs, h, w = struct.unpack('<IQIII', data[4:28])
        mips = struct.unpack('<I', data[44:48])[0]
        r.update(pvr='v3', w=w, h=h, mips=mips, fmt=V3.get(pf, 'v3pf_%d' % pf), pf=pf)
    else:
        hs,h,w,mips,fl,dl,bpp,rm,gm,bm,am,tag,ns = struct.unpack('<IIIIIIIIIII4sI', data[:52])
        if tag != b'PVR!':
            return {'err':'bad PVR tag %r' % tag}
        r.update(pvr='v2', w=w, h=h, mips=mips, fmt=V2.get(fl & 0xFF, 'v2pf_%x' % (fl & 0xFF)),
                 bpp=bpp, flags=hex(fl), alpha_mask=hex(am))
    return r

if __name__ == '__main__':
    d = sys.argv[1]
    rows = {}
    for p in sorted(glob.glob(os.path.join(d, '*.pvr.ccz'))):
        rows[os.path.basename(p)] = parse(p)
    json.dump(rows, open(sys.argv[2], 'w'), indent=1)
    c = collections.Counter(v.get('fmt', v.get('err')) for v in rows.values())
    print('formatos:', dict(c))
    tot = collections.defaultdict(int)
    for n, v in rows.items():
        if 'w' in v:
            v['pixels'] = v['w'] * v['h']
            tot['hd' if '-hd' in n else 'sd'] += v['pixels']
    print('pixeles totales (por variante, sin mips):', dict(tot))
    print('ccz bad len:', [n for n, v in rows.items() if not v.get('ok_len', True)])
    print('errores:', {n: v['err'] for n, v in rows.items() if 'err' in v})
    big = sorted(((v['w'], v['h'], n, v['fmt']) for n, v in rows.items() if 'w' in v), reverse=True)[:8]
    print('mayores:', big)
    npot = [n for n, v in rows.items() if 'w' in v and (v['w'] & (v['w']-1) or v['h'] & (v['h']-1))]
    print('NPOT:', npot)
