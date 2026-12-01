import sys, os, plistlib, collections
res = sys.argv[1]
d = plistlib.load(open(os.path.join(res, 'levels', 'Level001.plist'), 'rb'))
B = list(d['blockContainer'].values())
seen = set()
for t in ('solid', 'curved', 'damaging', 'trap', 'bouncy', 'shaky', 'checkpoint', 'BlockSpring', 'moving', 'light', 'particle'):
    ex = [b for b in B if b['type'] == t][:2]
    for b in ex:
        print('--', t, {k: (v if len(str(v)) < 140 else str(v)[:140] + '...') for k, v in b.items()})
print('\ntexturas de bloques solid (muestra):', collections.Counter(b['texture'] for b in B if b['type'] == 'solid').most_common(6))
print('texturas curved (muestra):', collections.Counter(b['texture'] for b in B if b['type'] == 'curved').most_common(6))
print('mType por type:', {t: dict(collections.Counter(b['mType'] for b in B if b['type'] == t)) for t in ('solid', 'curved', 'disabled', 'damaging')})
print('lockedTo ejemplo:', [(b['type'], b['lockedTo']) for b in B if 'lockedTo' in b][:5])
print('triggers Type:', dict(collections.Counter(t['Type'] for t in d['triggerContainer'].values())))
print('textContainer:', d['textContainer'])
print('itemContainer:', d['itemContainer'])
print('ejemplos de trigger por tipo:')
shown = set()
for t in d['triggerContainer'].values():
    if t['Type'] not in shown:
        shown.add(t['Type']); print('  ', t['Type'], {k: v for k, v in t.items() if k not in ('p_uID',)})
