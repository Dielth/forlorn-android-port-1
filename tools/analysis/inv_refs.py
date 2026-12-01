import sys, os, glob, plistlib, collections, re
app = sys.argv[1]
files = set(os.listdir(app))

sheet_ref = collections.Counter(); part_ref = collections.Counter(); part_keys = collections.Counter()
ex_sheet = {}; ex_part = {}
for p in sorted(glob.glob(os.path.join(app, '*.plist'))):
    n = os.path.basename(p)
    d = plistlib.load(open(p, 'rb'))
    if not isinstance(d, dict): continue
    if 'frames' in d and 'metadata' in d:
        t = d['metadata'].get('textureFileName')
        k = 'ext=' + (os.path.splitext(t)[1] if t else 'None') + (' existe' if t in files else ' NO existe')
        sheet_ref[k] += 1; ex_sheet.setdefault(k, (n, t))
        if '-hd' in n and t and '-hd' not in t: sheet_ref['hd-plist-apunta-a-sd'] += 1
    elif 'maxParticles' in d or 'emitterType' in d:
        tf = d.get('textureFileName'); td = d.get('textureImageData')
        k = 'file=%s data=%s' % (('ext' + os.path.splitext(tf)[1]) if tf else 'None', 'si' if td else 'no')
        if tf: k += ' existe' if tf in files else ' NO-existe'
        part_ref[k] += 1; ex_part.setdefault(k, (n, tf, len(td) if td else 0))
print('spritesheet textureFileName:', dict(sheet_ref)); print(' ej:', ex_sheet)
print('particulas textura:', dict(part_ref)); print(' ej:', ex_part)

# nombres de archivos mencionados dentro de plists de datos (niveles, defs): extensiones
refs = collections.Counter()
for n in ['Level001','Level002','enemyDefinitions','objectAnimation','projectileAnimation','playerItemSetup','ShopItems','Knight_AnimDesc','mapDefinitions']:
    s = open(os.path.join(app, n + '.plist'), 'rb').read()
    d = plistlib.loads(s)
    def walk(x):
        if isinstance(x, dict):
            for v in x.values(): yield from walk(v)
        elif isinstance(x, list):
            for v in x: yield from walk(v)
        elif isinstance(x, str): yield x
    strs = list(walk(d))
    hits = [t for t in strs if re.search(r'\.(png|plist|caf|mp3|pvr|ccz|fnt)$', t)]
    print(n, 'strings=%d con-extension=%d' % (len(strs), len(hits)), sorted(set(hits))[:8])
k = plistlib.loads(open(os.path.join(app, 'Knight_AnimDesc.plist'), 'rb').read())
print('Knight usedTextures:', k['usedTextures'] if len(str(k['usedTextures'])) < 300 else str(k['usedTextures'])[:300])
