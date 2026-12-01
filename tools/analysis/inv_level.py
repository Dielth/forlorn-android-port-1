import sys, os, plistlib, collections, re
res = sys.argv[1]
name = sys.argv[2] if len(sys.argv) > 2 else 'Level001'
d = plistlib.load(open(os.path.join(res, 'levels', name + '.plist'), 'rb'))

def pt(s):
    return [float(x) for x in re.findall(r'-?\d+(?:\.\d+)?', s)]

print('== claves de nivel ==')
for k, v in d.items():
    t = type(v).__name__
    print('  %-18s %-6s %s' % (k, t, len(v) if hasattr(v, '__len__') and not isinstance(v, str) else v))
print('levelSize', d['levelSize'], 'playerSpawn', d['playerSpawn'])
print('settings:', d['settings'])

print('\n== sheetContainer (hoja -> capa) ==')
byl = collections.defaultdict(list)
for k, v in d['sheetContainer'].items():
    byl[v['type']].append(v['texture'])
for t in sorted(byl):
    print('  %-4s %s' % (t, sorted(set(byl[t]))))

print('\n== blockContainer ==')
B = d['blockContainer']
vals = list(B.values()) if isinstance(B, dict) else B
keys = collections.Counter()
for b in vals:
    keys.update(b.keys())
print('  claves:', dict(keys))
for k in ('sheetType', 'spriteSheet', 'mType', 'type', 'darken', 'flipped'):
    c = collections.Counter(str(b.get(k)) for b in vals)
    print('  %-11s %s' % (k, dict(c.most_common(14))))
z = collections.defaultdict(list)
for b in vals:
    z[b.get('sheetType')].append(int(float(b.get('zValue', 0))))
print('  zValue por sheetType (min..max, n):')
for t in sorted(z):
    print('     %-4s %5d..%-5d n=%d' % (t, min(z[t]), max(z[t]), len(z[t])))
xs = [pt(b['position'])[0] for b in vals]; ys = [pt(b['position'])[1] for b in vals]
print('  posicion x %.0f..%.0f  y %.0f..%.0f' % (min(xs), max(xs), min(ys), max(ys)))
ex = vals[0]
print('  ejemplo:', ex)

print('\n== bgContainer ==')
G = d['bgContainer']; gv = list(G.values()) if isinstance(G, dict) else G
gk = collections.Counter()
for b in gv: gk.update(b.keys())
print('  claves:', dict(gk))
for k in ('bgType', 'spriteSheet', 'relativePosition', 'isLight', 'relativeGroup', 'groupID'):
    print('  %-17s %s' % (k, dict(collections.Counter(str(b.get(k)) for b in gv).most_common(10))))
gz = collections.defaultdict(list)
for b in gv: gz[b.get('bgType')].append(int(float(b.get('zValue', 0))))
for t in sorted(gz): print('     bgType %-6s z %d..%d n=%d' % (t, min(gz[t]), max(gz[t]), len(gz[t])))
print('  ejemplo:', gv[0])

print('\n== triggerContainer / npc / firefly ==')
T = d['triggerContainer']; tv = list(T.values()) if isinstance(T, dict) else T
print('  triggers:', len(tv), 'claves', dict(collections.Counter(k for t in tv for k in t.keys()).most_common(12)))
print('  tipos de trigger:', dict(collections.Counter(str(t.get('type') or t.get('triggerType') or t.get('class')) for t in tv).most_common(15)))
print('  ejemplo trigger:', tv[0])
N = d['npcContainer']; nv = list(N.values()) if isinstance(N, dict) else N
print('  npcs:', len(nv), 'claves', dict(collections.Counter(k for n in nv for k in n.keys()).most_common(14)))
print('  npc tipos:', dict(collections.Counter(str(n.get('npcType') or n.get('type') or n.get('name')) for n in nv).most_common(12)))
F = d['fireflyContainer']; fv = list(F.values()) if isinstance(F, dict) else F
print('  fireflies:', len(fv), 'ejemplo', fv[0] if fv else None)
