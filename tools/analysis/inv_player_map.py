import csv, sys, re, collections
rows = list(csv.DictReader(open(sys.argv[1], encoding='utf-8')))
by = collections.defaultdict(list)
for r in rows:
    by[r['namespace']].append((int(r['size']), r['name'], r['address']))
def show(c, maxn=140):
    fs = sorted(by.get(c, []), key=lambda t: -t[0])
    print('\n== %s (%d metodos) =='  % (c, len(fs)))
    print('  ' + ' | '.join('%s[%d]' % (n, s) for s, n, a in fs[:maxn]))
for c in ('Player', 'Actor', 'BaseGameEntity'):
    show(c)
print('\n== metodos de CUALQUIER clase con pistas de colision/suelo/camara/entrada ==')
pat = re.compile(r'(?i)collid|collision|ground|floor|platform|slope|curve|raycast|hitTest|intersect|camera|touch|dpad|joystick|button|moveLeft|moveRight|jump')
hit = [(r['namespace'], r['name'], int(r['size'])) for r in rows if pat.search(r['name']) and r['namespace'] in
       ('PlayLayer', 'ControlLayer', 'Block', 'BlockContainer', 'MovableBlock', 'CurvedBlock', 'InteractiveBlock', 'GameManager', 'BaseGameEntity', 'Actor', 'Player', 'ButtonSprite', 'GameToolbox', 'MathHelper', 'UtilityClass')]
for ns, n, s in sorted(hit):
    print('  %-18s %-48s %d' % (ns, n, s))
for c in ('CurvedBlock', 'BlockContainer', 'MovableBlock', 'ControlLayer'):
    show(c, 60)
