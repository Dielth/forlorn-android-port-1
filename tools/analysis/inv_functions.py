import csv, sys, re, collections
rows = list(csv.DictReader(open(sys.argv[1], encoding='utf-8')))
print('funciones:', len(rows))
named = [r for r in rows if not re.match(r'^(FUN_|thunk_FUN_|LAB_|SUB_)', r['name'])]
print('con nombre (no FUN_/thunk_FUN_):', len(named), '(%.1f %%)' % (100 * len(named) / len(rows)))
ns = collections.Counter(r['namespace'] for r in rows if r['namespace'] and r['namespace'] != 'Global')
print('espacios de nombres distintos:', len(ns))
print('\ntop 40 clases por numero de funciones:')
for k, v in ns.most_common(40):
    print('  %4d  %s' % (v, k))
tot = sum(int(r['size']) for r in rows)
print('\nbytes de codigo en funciones:', tot)
# clases del juego de interes
interest = ['Player', 'PlayLayer', 'PlayerAnimationManager', 'Actor', 'SmartActor', 'NPC', 'Block', 'CollisionHelper', 'GameManager',
            'LevelScene', 'PlayScene', 'FLObjectManager', 'ControlLayer', 'TriggerEvent', 'NPCManager', 'StateMachine', 'ItemManager']
print('\nfunciones por clase de interes:')
for c in interest:
    fs = [r for r in rows if r['namespace'] == c]
    print('  %-24s %3d  ej: %s' % (c, len(fs), ', '.join(r['name'] for r in fs[:5])))
sample = [r for r in named if r['namespace'] in ('Player',)]
print('\nPlayer: nombres:', [r['name'] for r in sample][:60])
