"""Fase 0: metadatos Mach-O/ObjC (solo lectura, solo stdlib).
Extrae: cabecera, load commands, dylibs, secciones, nombres de clases/metodos ObjC y strings clave."""
import sys, struct, re, json, collections

path, outdir = sys.argv[1], sys.argv[2]
d = open(path, 'rb').read()
magic = struct.unpack('<I', d[:4])[0]
info = {'size': len(d)}
if magic in (0xCAFEBABE, 0xBEBAFECA):
    n = struct.unpack('>I', d[4:8])[0]
    archs = []
    for i in range(n):
        ct, cs, off, sz, al = struct.unpack('>iiIII', d[8+20*i:28+20*i])
        archs.append((hex(ct), cs, off, sz))
    info['fat'] = archs
    # tomar primera slice
    off = archs[0][2]; d = d[off:off+archs[0][3]]
    magic = struct.unpack('<I', d[:4])[0]
info['magic'] = hex(magic)
cputype, cpusub, ftype, ncmds, szcmds, flags = struct.unpack('<iiIIII', d[4:28])
info.update(cputype=cputype, cpusub=cpusub, filetype=ftype, flags=hex(flags))
off = 28
dylibs, sections, extra = [], [], {}
cryptid = None
for _ in range(ncmds):
    cmd, sz = struct.unpack('<II', d[off:off+8])
    if cmd in (0xC, 0x1C, 0x8000001C, 0xD):  # LOAD_DYLIB, LOAD_WEAK, REEXPORT
        nameoff = struct.unpack('<I', d[off+8:off+12])[0]
        nm = d[off+nameoff:off+sz].split(b'\0')[0].decode()
        dylibs.append(('weak ' if cmd == 0x8000001C else '') + nm)
    elif cmd == 0x1:  # SEGMENT
        segname = d[off+8:off+24].split(b'\0')[0].decode()
        nsects = struct.unpack('<I', d[off+48:off+52])[0]
        for s in range(nsects):
            so = off + 56 + 68*s
            sname = d[so:so+16].split(b'\0')[0].decode()
            sseg = d[so+16:so+32].split(b'\0')[0].decode()
            addr, ssize, soff = struct.unpack('<III', d[so+32:so+44])
            sections.append((sseg, sname, addr, ssize, soff))
    elif cmd == 0x21:  # ENCRYPTION_INFO
        cryptoff, cryptsize, cryptid = struct.unpack('<III', d[off+8:off+20])
    elif cmd == 0x24:  # VERSION_MIN_IPHONEOS
        extra['min_ios'] = '%d.%d' % (struct.unpack('<I', d[off+8:off+12])[0] >> 16,
                                      (struct.unpack('<I', d[off+8:off+12])[0] >> 8) & 0xff)
    off += sz
info['dylibs'] = dylibs
info['cryptid'] = cryptid
info.update(extra)
info['sections'] = [s for s in sections if s[1].startswith('__objc') or s[1] in ('__text', '__cstring', '__data')]

def cstrings(secname, segname=None):
    for sg, nm, addr, size, so in sections:
        if nm == secname and (segname is None or sg == segname):
            return [x.decode('latin1') for x in d[so:so+size].split(b'\0') if x]
    return []

classes = cstrings('__objc_classname')
meths = cstrings('__objc_methname')
cstr = cstrings('__cstring')
info['n_classes'] = len(classes); info['n_methnames'] = len(meths); info['n_cstrings'] = len(cstr)
json.dump(info, open(outdir + '/macho_info.json', 'w'), indent=1)
open(outdir + '/objc_classes.txt', 'w').write('\n'.join(sorted(classes)))
open(outdir + '/objc_methnames.txt', 'w').write('\n'.join(sorted(set(meths))))
open(outdir + '/cstrings.txt', 'w', encoding='utf-8').write('\n'.join(cstr))
print(json.dumps({k: v for k, v in info.items() if k != 'sections'}, indent=1))
print('secciones objc:', [(s[1], s[3]) for s in info['sections']])
