"""Fase 0: estimacion de memoria de texturas por nivel (solo lectura, solo stdlib)."""
import sys, os, json, plistlib

app, texjson = sys.argv[1], sys.argv[2]
tex = json.load(open(texjson))
BPP = {'RGBA4444': 2, 'RGBA8888': 4, 'PVRTC_4bpp': 0.5}

def mb(name_ccz):
    v = tex.get(name_ccz)
    if not v or 'w' not in v: return None
    return v['w'] * v['h'] * BPP.get(v['fmt'], 4) / 1048576

for n in ['Level001','Level002','Level003','Level004','Level005','LevelCave']:
    d = plistlib.load(open(os.path.join(app, n + '.plist'), 'rb'))
    sc = d.get('sheetContainer')
    print('==', n, 'sheetContainer:', type(sc).__name__, (len(sc) if sc is not None else None))
    items = sc if isinstance(sc, list) else list(sc.values()) if isinstance(sc, dict) else []
    names = []
    for it in items:
        if isinstance(it, str): names.append(it)
        elif isinstance(it, dict):
            names += [v for v in it.values() if isinstance(v, str)]
    sd = hd = 0; unk = []
    for s in sorted(set(names)):
        base = s.replace('.plist', '')
        a = mb(base + '.pvr.ccz'); b = mb(base + '-hd.pvr.ccz')
        if a is None and b is None: unk.append(s); continue
        sd += a or 0; hd += b if b is not None else (a or 0)
    print('   hojas:', sorted(set(names)))
    print('   MB aprox: sd=%.1f  hd=%.1f  sin-resolver=%s' % (sd, hd, unk))
