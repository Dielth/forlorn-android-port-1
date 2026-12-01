"""Resuelve direcciones de CFString (0x1dxxxx) y de cadenas C en un volcado de FL_Decompile.
Uso: resolve_cfstr.py <entrada.c> <salida.c>   (anota cada 0x...... que apunte a una CFString/cstring con  /*"texto"*/ )
Solo lectura sobre el binario extraido (nunca modifica el IPA)."""
import os, re, struct, sys
BIN = os.environ['FORLORN_BIN']   # ruta al binario Mach-O extraido de tu IPA
d = open(BIN, 'rb').read()
base = 0
if d[:4] == b'\xca\xfe\xba\xbe':                       # fat: tomar la rebanada armv7
    n = struct.unpack('>I', d[4:8])[0]
    for i in range(n):
        ct, cs, off, size, al = struct.unpack('>5I', d[8 + 20 * i: 28 + 20 * i])
        if ct == 12: base = off; break
    d = d[base:base + size]
assert d[:4] == b'\xce\xfa\xed\xfe', 'no es Mach-O armv7'
ncmds = struct.unpack('<I', d[16:20])[0]
segs = []
p = 28
for _ in range(ncmds):
    cmd, sz = struct.unpack('<II', d[p:p + 8])
    if cmd == 1:
        name = d[p + 8:p + 24].rstrip(b'\0')
        vmaddr, vmsize, fileoff, filesize = struct.unpack('<4I', d[p + 24:p + 40])
        segs.append((vmaddr, vmsize, fileoff, filesize))
    p += sz
def off(va):
    for vmaddr, vmsize, fo, fs in segs:
        if vmaddr <= va < vmaddr + min(vmsize, fs if fs else vmsize):
            return fo + va - vmaddr
    return None
def cstr(va):
    o = off(va)
    if o is None: return None
    e = d.find(b'\0', o, o + 400)
    if e < 0: return None
    s = d[o:e]
    if not s or any(c < 9 or (13 < c < 32) for c in s): return None
    try: return s.decode('utf-8')
    except Exception: return None
def resolve(va):
    s = cstr(va)                                         # cadena C directa (selectores, nombres de fichero)
    if s is not None and len(s) >= 1 and re.match(r'^[\x20-\x7e\u00a0-\uffff]+$', s): 
        o = off(va)
        # CFString: {isa, flags, ptr, len}; si los 4 bytes del inicio parecen isa (puntero) intentarlo primero
    o = off(va)
    if o is not None and o + 16 <= len(d):
        isa, flags, ptr, ln = struct.unpack('<4I', d[o:o + 16])
        if 0 < ln < 300 and off(ptr) is not None and (flags & 0xff) in (0xc8, 0xd0, 0xc8 | 0x10, 0xc8, 0xc0, 0x7c8, 0x7c8 & 0xff):
            t = cstr(ptr)
            if t is not None and len(t.encode('utf-8')) == ln: return t
        t = None
        if 0 < ln < 300 and off(ptr) is not None:
            t = cstr(ptr)
            if t is not None and len(t.encode('utf-8')) == ln: return t
    return s
tok = re.compile(r'\b0x[0-9a-fA-F]{5,6}\b')
cache = {}
def sub(m):
    va = int(m.group(0), 16)
    if va < 0x1000 or va > 0x400000: return m.group(0)
    if va not in cache:
        cache[va] = resolve(va)
    r = cache[va]
    return m.group(0) if not r else m.group(0) + '/*"' + r.replace('*/', '* /') + '"*/'
src = open(sys.argv[1], encoding='utf-8', errors='replace').read()
open(sys.argv[2], 'w', encoding='utf-8').write(tok.sub(sub, src))
print('resueltas', sum(1 for v in cache.values() if v), 'de', len(cache))
