"""Resume un desensamblado de FL_Disasm: para cada llamada a objc_msgSend / funciones, muestra el selector y los
argumentos numericos (r2,r3) deducidos siguiendo movw/movt/movs/mov.w/ldr literal/vldr literal (recorrido lineal).
Uso: asm_calls.py <archivo.asm> [nombre_funcion_parcial]"""
import re, struct, sys

path = sys.argv[1]
want = sys.argv[2] if len(sys.argv) > 2 else None
txt = open(path, encoding='utf-8', errors='replace').read().split('// ====')


def f32(u):
    return struct.unpack('<f', struct.pack('<I', u & 0xffffffff))[0]


def fmt(u):
    if u is None:
        return '?'
    v = f32(u)
    if u == 0 or abs(v) < 1e-30 or v != v or abs(v) > 1e9:
        return '%d' % (u if u < 0x80000000 else u - (1 << 32))
    if abs(u) < 0x100000 or (u & 0xffff0000) in (0xffff0000,):
        return '%d' % (u if u < 0x80000000 else u - (1 << 32))
    return '%g' % v


imm = lambda s: int(s, 16) if s.lower().startswith('0x') else int(s)
for blk in txt[1:]:
    head, _, body = blk.partition('\n')
    if want and want not in head:
        continue
    print('\n==== %s' % head.strip())
    reg = {}
    sel = None
    for line in body.splitlines():
        m = re.match(r'([0-9a-f]{8}): (\S+)\s*(.*)', line)
        if not m:
            continue
        addr, op, rest = m.groups()
        rest0 = rest.split(';')[0].strip()
        lit = re.findall(r'; \[[0-9a-f]+\]=0x([0-9a-f]{8})(?: f=\S+ i=\S+)?(?: "([^"]*)")?', rest)
        args = [a.strip() for a in rest0.split(',')]
        try:
            if op in ('movw', 'movs', 'mov.w', 'mov', 'movs.w') and len(args) == 2 and args[1].startswith('#'):
                reg[args[0]] = imm(args[1][1:]) & 0xffffffff
            elif op == 'movt' and len(args) == 2:
                lo = reg.get(args[0], 0) & 0xffff
                reg[args[0]] = ((imm(args[1][1:]) & 0xffff) << 16) | lo
            elif op in ('mov', 'mov.w') and len(args) == 2 and args[1] in reg:
                reg[args[0]] = reg[args[1]]
            elif op.startswith('ldr') and lit:
                u = int(lit[0][0], 16)
                s = lit[0][1] if lit[0][1] else None
                if s and args[0] == 'r1':
                    sel = s
                reg[args[0]] = u
            elif op.startswith('vldr') and lit:
                reg[args[0]] = int(lit[0][0], 16)
            elif op == 'vmov' and len(args) == 2 and args[0].startswith('r') and args[1] in reg:
                reg[args[0]] = reg[args[1]]
            elif op == 'vmov' and len(args) == 2 and args[0].startswith('s') and args[1] in reg:
                reg[args[0]] = reg[args[1]]
        except Exception:
            pass
        if op.startswith('blx') or op.startswith('bl'):
            tgt = rest0
            if sel:
                print('  %s CALL [%s] r2=%s r3=%s' % (addr, sel, fmt(reg.get('r2')), fmt(reg.get('r3'))))
                sel = None
            elif 'objc_msgSend' not in tgt:
                print('  %s call %s r0=%s r1=%s r2=%s' % (addr, tgt, fmt(reg.get('r0')), fmt(reg.get('r1')), fmt(reg.get('r2'))))
