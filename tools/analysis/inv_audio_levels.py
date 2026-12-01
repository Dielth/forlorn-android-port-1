"""Fase 0: audio CAF, niveles, mapas, tienda (solo lectura, solo stdlib)."""
import sys, os, glob, struct, plistlib, collections

app = sys.argv[1]

print('== CAF ==')
fm = collections.Counter(); rates = collections.Counter(); tot = 0
for p in sorted(glob.glob(os.path.join(app, '*.caf'))):
    d = open(p, 'rb').read()
    if d[:4] != b'caff':
        fm[('NO-CAF:' + repr(d[:12]), 0, 0)] += 1
        print('  no-CAF:', os.path.basename(p), d[:16])
        continue
    off = 8
    while off < len(d):
        ct = d[off:off+4]; sz = struct.unpack('>q', d[off+4:off+12])[0]
        if ct == b'desc':
            sr, fid, flg, bpp, fpp, ch, bits = struct.unpack('>d4sIIIII', d[off+12:off+44])
            fm[(fid.decode('latin1'), ch, bits)] += 1; rates[int(sr)] += 1
            break
        off += 12 + sz
print(' formatos (id, canales, bits):', dict(fm)); print(' sample rates:', dict(rates))
print(' mp3:', [os.path.basename(p) for p in glob.glob(os.path.join(app, '*.mp3'))])

print('\n== mapDefinitions ==')
m = plistlib.load(open(os.path.join(app, 'mapDefinitions.plist'), 'rb'))
lv = m['Levels']
print(' tipo', type(lv).__name__, 'n =', len(lv))
items = lv.items() if isinstance(lv, dict) else enumerate(lv)
for k, v in list(items)[:60]:
    print('  ', k, {kk: (vv if not isinstance(vv, (dict, list)) else type(vv).__name__) for kk, vv in (v.items() if isinstance(v, dict) else [('v', v)])})

print('\n== Niveles ==')
for n in ['Level001','Level002','Level003','Level004','Level005','LevelCave']:
    d = plistlib.load(open(os.path.join(app, n + '.plist'), 'rb'))
    print(' ', n, {k: len(v) if hasattr(v, '__len__') and not isinstance(v, str) else v for k, v in d.items()})

print('\n== enemyDefinitions / tienda / items ==')
for n in ['enemyDefinitions','ShopItems','ShopItems2','playerItemSetup','objectAnimation','projectileAnimation']:
    d = plistlib.load(open(os.path.join(app, n + '.plist'), 'rb'))
    print(' ', n, len(d), 'entradas')
sh = plistlib.load(open(os.path.join(app, 'ShopItems.plist'), 'rb'))
k0 = next(iter(sh)); print('  ejemplo ShopItems:', k0, sh[k0])
print(' IAP-like keys:', [k for k in list(sh)+list(plistlib.load(open(os.path.join(app,'ShopItems2.plist'),'rb'))) if 'com.' in k or 'iap' in k.lower()][:10])

print('\n== Texturas referenciadas en AnimDesc ==')
miss = []; refs = 0
for p in glob.glob(os.path.join(app, '*_AnimDesc.plist')) + [os.path.join(app, 'BBAnimationDesc.plist'), os.path.join(app, 'FireImpAnimationDesc.plist')]:
    d = plistlib.load(open(p, 'rb'))
    for t in d.get('usedTextures', []):
        refs += 1
        name = t if isinstance(t, str) else str(t)
        if not any(os.path.exists(os.path.join(app, name + s)) for s in ('', '.plist', '.pvr.ccz')):
            miss.append((os.path.basename(p), name))
print(' referencias:', refs, 'sin archivo:', miss[:20])
