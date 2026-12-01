import sys, os, plistlib, re
res = sys.argv[1]
for name in ['Level001', 'Level002', 'Level003', 'Level004', 'Level005', 'LevelCave']:
    d = plistlib.load(open(os.path.join(res, 'levels', name + '.plist'), 'rb'))
    sc = d['sheetContainer']
    rows = sorted(((int(re.sub(r'\D', '', k) or 0), k, v['type'], v['texture']) for k, v in sc.items()))
    print('== %s: %d lotes (indice -> capa:hoja)' % (name, len(rows)))
    print('  ' + '  '.join('%d=%s:%s' % (i, t, s.replace('Sheet', '').replace('_', '')) for i, k, t, s in rows))
    seq = []
    for i, k, t, s in rows:
        if not seq or seq[-1] != t: seq.append(t)
    print('  secuencia de capas por indice:', ' > '.join(seq))
    print('  (extra de claves de nivel):', {k: (v if not hasattr(v, '__len__') or isinstance(v, str) else len(v)) for k, v in d.items() if k in ('textContainer', 'itemContainer', 'setup')})
