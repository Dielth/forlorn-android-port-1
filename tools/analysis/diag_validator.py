import sys, os, plistlib, collections, subprocess
import numpy as np
base = sys.argv[1]
res = os.path.join(base, 'personal', 'textures_png', 'Resources')

# (a) *_walk_001.png en AnimDesc?
k = plistlib.load(open(os.path.join(res, 'data', 'Knight_AnimDesc.plist'), 'rb'))
print('(a) AnimDesc claves:', list(k.keys()))
ac = k['animationContainer']
print('    animationContainer tipo', type(ac).__name__, 'n=', len(ac), 'ej claves:', list(ac.keys())[:6] if isinstance(ac, dict) else None)
hit = [s for s in str(k).split("'") if 'Knight_walk_001' in s]
print('    "Knight_walk_001" aparece en AnimDesc:', bool(hit), hit[:3])
e = plistlib.load(open(os.path.join(res, 'data', 'enemyDefinitions.plist'), 'rb'))
print('    enemyDefinitions Knight entry:', {kk: v for kk, v in (e.get('Knight') or {}).items() if isinstance(v, (str, int, float))} if 'Knight' in e else 'sin clave Knight; claves ej: %s' % list(e)[:8])

# (b) alias light/particle
def frames(sheet):
    d = plistlib.load(open(os.path.join(res, sheet + '.plist'), 'rb')); return set(d['frames'])
L, P = frames('lightSheet'), frames('particleImgSheet')
tex = collections.defaultdict(set)
for lv in ['Level001', 'Level002', 'Level003', 'LevelCave']:
    d = plistlib.load(open(os.path.join(res, 'levels', lv + '.plist'), 'rb'))
    def walk(x):
        if isinstance(x, dict):
            if x.get('spriteSheet') in ('light', 'particle') and isinstance(x.get('texture'), str):
                tex[x['spriteSheet']].add(x['texture'])
            for v in x.values(): walk(v)
        elif isinstance(x, list):
            for v in x: walk(v)
    walk(d)
for alias, names in tex.items():
    ref = L if alias == 'light' else P
    print('(b) alias %s: %d texturas distintas; en %s: %d; fuera: %s' % (alias, len(names), 'lightSheet' if alias == 'light' else 'particleImgSheet', len(names & ref), sorted(names - ref)[:6]))

# (c) loop_08: alineacion y cola
ff = sys.argv[2]
def pcm(path):
    r = subprocess.run([ff, '-v', 'error', '-i', path, '-f', 's16le', '-ac', '2', '-ar', '44100', '-'], capture_output=True)
    return np.frombuffer(r.stdout, '<i2').reshape(-1, 2).astype(np.float64)
tmp = os.path.join(base, 'work', 'pipeline_tmp'); os.makedirs(tmp, exist_ok=True)
import zipfile
z = zipfile.ZipFile(os.path.join(base, 'original', 'Forlorn_1.9c.ipa'))
open(os.path.join(tmp, 'loop_08.caf'), 'wb').write(z.read('Payload/Forlorn.app/loop_08.caf'))
a = pcm(os.path.join(tmp, 'loop_08.caf')); b = pcm(os.path.join(res, 'songs', 'loop_08.ogg'))
print('(c) muestras fuente=%d ogg=%d' % (len(a), len(b)))
n = 40000
A = a[:n, 0]; best = None
for off in range(0, 3000):
    seg = b[off:off + n, 0]
    if len(seg) < n: break
    err = np.abs(seg - A).mean()
    if best is None or err < best[0]: best = (err, off)
print('    mejor desplazamiento ogg respecto a fuente: %d muestras (error medio %.1f; rms fuente %.1f)' % (best[1], best[0], np.sqrt((A**2).mean())))
print('    rms primeras 1000 muestras ogg=%.1f fuente=%.1f ; ultimas 1000 ogg=%.1f fuente=%.1f' % (
    np.sqrt((b[:1000]**2).mean()), np.sqrt((a[:1000]**2).mean()), np.sqrt((b[-1000:]**2).mean()), np.sqrt((a[-1000:]**2).mean())))
print('    pico fuente=%d ogg=%d' % (np.abs(a).max(), np.abs(b).max()))
