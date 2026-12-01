"""Muestra una funcion de un volcado de FL_Decompile sin las declaraciones de variables (ruido).
Uso: show_fn.py <archivo.c> <direccion|nombre> [max_lineas]"""
import re, sys
path, key = sys.argv[1], sys.argv[2]
maxl = int(sys.argv[3]) if len(sys.argv) > 3 else 400
txt = open(path, encoding='utf-8', errors='replace').read().splitlines()
start = None
for i, l in enumerate(txt):
    if l.startswith('// ====') and key in l:
        start = i; break
if start is None:
    sys.exit('no encontrada: ' + key)
end = next((j for j in range(start + 1, len(txt)) if txt[j].startswith('// ====')), len(txt))
decl = re.compile(r'^\s+(undefined\d*|float|int|uint|bool|double|char|byte|short|ID|SEL|CGPoint|CGRect|CGSize|ulonglong|longlong|ushort|code|float10)\s+[\*\w_\[\]]+(\s*,\s*[\*\w_\[\]]+)*\s*(\[\d+\])?;$')
out = []
for l in txt[start:end]:
    if decl.match(l) or l.strip() == '' or l.startswith('/* Function Stack'):
        continue
    out.append(l)
print('\n'.join(out[:maxl]))
