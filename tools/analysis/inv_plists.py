"""Fase 0: inventario de plists (solo lectura, solo stdlib)."""
import sys, os, glob, json, plistlib, collections

app = sys.argv[1]
tex = json.load(open(sys.argv[2]))

print('== Texturas no-RGBA4444 ==')
for n, v in sorted(tex.items()):
    if v.get('fmt') != 'RGBA4444':
        print(' ', n, v['fmt'], v['w'], 'x', v['h'], 'pvr', v['pvr'])

info = plistlib.load(open(os.path.join(app, 'Info.plist'), 'rb'))
print('\n== Info.plist ==')
for k in ('CFBundleIdentifier','CFBundleVersion','CFBundleExecutable','MinimumOSVersion',
          'UIDeviceFamily','UIRequiredDeviceCapabilities','DTPlatformVersion','DTSDKName',
          'DTXcode','UIStatusBarHidden','CFBundleURLTypes'):
    print(' ', k, '=', info.get(k))

kinds = collections.Counter()
bad = []
for p in sorted(glob.glob(os.path.join(app, '*.plist'))):
    n = os.path.basename(p)
    if n in ('Info.plist','Entitlements.plist','ResourceRules.plist'):
        continue
    try:
        d = plistlib.load(open(p, 'rb'))
    except Exception as e:
        bad.append((n, str(e)))
        continue
    if isinstance(d, dict) and 'frames' in d and 'metadata' in d:
        kinds['spritesheet'] += 1
    elif isinstance(d, dict) and ('maxParticles' in d or 'emitterType' in d):
        kinds['particle'] += 1
    else:
        kinds['other'] += 1
        top = list(d.keys())[:6] if isinstance(d, dict) else type(d).__name__ + '[%d]' % len(d)
        print('  other:', n, type(d).__name__, top)
print('\nclasificacion:', dict(kinds))
print('plist ilegibles:', bad)

# metadata de spritesheets: formato y textura referenciada
fmts = collections.Counter()
missing_tex = []
frames_total = 0
for p in sorted(glob.glob(os.path.join(app, '*.plist'))):
    try:
        d = plistlib.load(open(p, 'rb'))
    except Exception:
        continue
    if isinstance(d, dict) and 'frames' in d and 'metadata' in d:
        m = d['metadata']
        fmts[m.get('format')] += 1
        frames_total += len(d['frames'])
        t = m.get('textureFileName') or (m.get('target') or {}).get('textureFileName')
        if t and not os.path.exists(os.path.join(app, t)):
            missing_tex.append((os.path.basename(p), t))
print('spritesheet format:', dict(fmts), 'frames totales:', frames_total)
print('textureFileName inexistente:', missing_tex)
