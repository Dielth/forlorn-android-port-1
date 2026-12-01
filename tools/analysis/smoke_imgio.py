import sys, os, glob, time
sys.path.insert(0, sys.argv[1])           # assets_pipeline
import numpy as np
from PIL import Image
import imgio

app, out = sys.argv[2], sys.argv[3]
os.makedirs(out, exist_ok=True)

t0 = time.time(); ok = bad = 0; slow = []
for p in sorted(glob.glob(os.path.join(app, '*.png'))):
    t = time.time()
    try:
        rgba = imgio.decode_cgbi(open(p, 'rb').read())
        Image.fromarray(rgba, 'RGBA').save(os.path.join(out, 'cgbi_' + os.path.basename(p)))
        ok += 1
    except Exception as e:
        bad += 1; print('FALLO', os.path.basename(p), e)
    if time.time() - t > 3: slow.append((os.path.basename(p), round(time.time() - t, 1)))
print('CgBI ok=%d fallos=%d en %.1fs  lentos=%s' % (ok, bad, time.time() - t0, slow))

for n in ['cave_bg_01', 'forest_bg_01', 'village_bg_01', 'village_bg_02', 'lightSheet',
          'Witch_Sheet-hd', 'CommonSheet_01', 'MenuSheet']:
    t = time.time()
    r = imgio.decode_pvr_ccz(open(os.path.join(app, n + '.pvr.ccz'), 'rb').read())
    Image.fromarray(r['rgba'], 'RGBA').save(os.path.join(out, 'pvr_' + n + '.png'))
    print('%-16s %-11s %4dx%-4d premult=%-5s viol=%.5f  %.2fs' % (n, r['fmt'], r['w'], r['h'], r['premult'], r['viol'], time.time() - t))
