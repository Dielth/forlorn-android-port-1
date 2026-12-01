"""Validador y generador del informe de huecos. Trabaja sobre la SALIDA (Resources/)."""
import collections
import plistlib
import re
from pathlib import Path

from PIL import Image

NUM = re.compile(r'-?\d+(?:\.\d+)?')


def _nums(s):
    return [float(x) for x in NUM.findall(s)]


def _walk(x):
    if isinstance(x, dict):
        yield x
        for v in x.values():
            yield from _walk(v)
    elif isinstance(x, list):
        for v in x:
            yield from _walk(v)


def _strings(x):
    if isinstance(x, dict):
        for v in x.values():
            yield from _strings(v)
    elif isinstance(x, list):
        for v in x:
            yield from _strings(v)
    elif isinstance(x, str):
        yield x


def run(res: Path, audio_names: set, mp3_names: set):
    """Devuelve (issues, stats). issue = (severidad, codigo, mensaje). severidad: ERROR | WARN | INFO."""
    issues = []
    def add(sev, code, msg): issues.append((sev, code, msg))

    pngs = {p.name: p for p in res.glob('*.png')}
    sheets = {}                     # (base, tier) -> dict(frames, size, png)
    frame_index = collections.defaultdict(set)    # frame -> {base}
    sheet_names = set()

    # ---- spritesheets (plist plano en Resources)
    for p in sorted(res.glob('*.plist')):
        try:
            d = plistlib.loads(p.read_bytes())
        except Exception as e:
            add('ERROR', 'plist-ilegible', '%s: %s' % (p.name, e)); continue
        if 'frames' not in d or 'metadata' not in d:
            add('WARN', 'plist-plano-no-sheet', p.name); continue
        stem = p.stem
        tier = 'hd' if stem.endswith('-hd') else 'sd'
        base = stem[:-3] if tier == 'hd' else stem
        tex = d['metadata'].get('textureFileName')
        if tex not in pngs:
            add('ERROR', 'sheet-sin-png', '%s -> %s' % (p.name, tex)); continue
        with Image.open(pngs[tex]) as im:
            tw, th = im.size
        msize = d['metadata'].get('size')
        if msize:
            mw, mh = _nums(msize)[:2]
            if abs(mw - tw) > 1 or abs(mh - th) > 1:
                add('WARN', 'sheet-size-distinto', '%s: plist %dx%d, png %dx%d' % (p.name, mw, mh, tw, th))
        names = set()
        for fname, fd in d['frames'].items():
            names.add(fname)
            x, y, w, h = _nums(fd.get('frame', fd.get('textureRect', '')))[:4]
            if fd.get('rotated') or fd.get('textureRotated'):
                w, h = h, w
            if x < -1 or y < -1 or x + w > tw + 1 or y + h > th + 1:
                if w == 0 and h == 0:      # frame vacio del original (p. ej. ultimo frame de muerte): inofensivo
                    add('INFO', 'frame-vacio-fuera-de-textura', '%s:%s' % (p.name, fname))
                else:
                    add('ERROR', 'frame-fuera-de-textura', '%s:%s rect(%g,%g,%g,%g) tex %dx%d' % (p.name, fname, x, y, w, h, tw, th))
            if tier == 'sd':
                frame_index[fname].add(base)
        sheets[(base, tier)] = dict(names=names, size=(tw, th), png=tex)
        if tier == 'sd':
            sheet_names.add(base)

    # ---- pares sd/hd
    only_sd, only_hd, name_mismatch, scale_odd = [], [], [], []
    for base in sorted({b for b, _ in sheets}):
        sd, hd = sheets.get((base, 'sd')), sheets.get((base, 'hd'))
        if sd and not hd: only_sd.append(base)
        elif hd and not sd: only_hd.append(base)
        elif sd and hd:
            if sd['names'] != hd['names']:
                name_mismatch.append('%s (solo-sd=%d solo-hd=%d)' % (base, len(sd['names'] - hd['names']), len(hd['names'] - sd['names'])))
            ws, hs = sd['size']; wh, hh = hd['size']
            if abs(wh - 2 * ws) > 2 or abs(hh - 2 * hs) > 2:
                scale_odd.append('%s sd=%dx%d hd=%dx%d' % (base, ws, hs, wh, hh))
    for b in only_sd: add('INFO', 'sheet-solo-sd', b)
    for b in only_hd: add('WARN', 'sheet-solo-hd', b)
    for m in name_mismatch: add('WARN', 'frames-distintos-sd-hd', m)
    for m in scale_odd: add('INFO', 'hd-no-es-2x-de-sd', m)

    plist_tex = {s['png'] for s in sheets.values()}
    nosheet = sorted(n for n in pngs if n not in plist_tex)
    # texturas sueltas: PNG sin plist (fuentes, UI suelta, fondos): solo informativo

    def png_or_frame(name):
        return name in pngs or name in frame_index

    all_data = []
    for sub in ('particles', 'data', 'levels'):
        for p in sorted((res / sub).glob('*.plist')):
            try:
                all_data.append((sub, p.name, plistlib.loads(p.read_bytes())))
            except Exception as e:
                add('ERROR', 'plist-ilegible', '%s/%s: %s' % (sub, p.name, e))

    plist_files = {p.name for p in res.rglob('*.plist')}
    audio_ok = audio_names | mp3_names

    # ---- particulas
    for sub, n, d in all_data:
        if sub != 'particles': continue
        t = d.get('textureFileName')
        if t and not png_or_frame(t):
            add('ERROR', 'particula-textura-no-resuelta', '%s -> %s' % (n, t))

    # ---- AnimDesc / data
    # los nombres '<Enemigo>_walk_001.png' de enemyDefinitions son claves del animationContainer de su AnimDesc
    anim_keys = {}
    for sub, n, d in all_data:
        if sub == 'data' and isinstance(d, dict) and isinstance(d.get('animationContainer'), dict):
            anim_keys[n] = set(d['animationContainer'])
    anim_union = set().union(*anim_keys.values()) if anim_keys else set()
    for sub, n, d in all_data:
        if sub != 'data': continue
        for node in _walk(d):
            t = node.get('texture')
            if isinstance(t, str) and t.endswith('.png') and not png_or_frame(t):
                own = anim_keys.get(node.get('animDesc'), set())
                if t in own:
                    continue
                if t in anim_union:
                    add('WARN', 'anim-frame-en-otro-animdesc', '%s -> %s' % (n, t))
                else:
                    add('ERROR', 'anim-frame-no-resuelto', '%s -> %s' % (n, t))
        for s in _strings(d):
            if s.endswith('.plist') and s not in plist_files:
                # el IPA no lo trae: hueco heredado del original (probable referencia muerta)
                add('WARN', 'referencia-ausente-en-el-original', '%s -> %s' % (n, s))
            elif s.endswith(('.caf', '.mp3')) and s not in audio_ok:
                add('ERROR', 'audio-referenciado-no-existe', '%s -> %s' % (n, s))

    # ---- niveles
    lvl_stats = {}
    for sub, n, d in all_data:
        if sub != 'levels': continue
        checked = bad = 0
        for node in _walk(d):
            t, ss = node.get('texture'), node.get('spriteSheet')
            if isinstance(t, str) and isinstance(ss, str) and ss:
                checked += 1
                if ss == 'particle':           # alias: 'texture' es el nombre de un plist de particulas
                    if t not in plist_files:
                        bad += 1; add('ERROR', 'nivel-particula-no-existe', '%s: %s' % (n, t))
                    continue
                if ss == 'light':              # alias de lightSheet (verificado: 2/2 texturas en esa hoja)
                    ss = 'lightSheet'
                if ss not in sheet_names:
                    bad += 1; add('ERROR', 'nivel-hoja-no-existe', '%s: spriteSheet=%s' % (n, ss)); continue
                if t not in sheets[(ss, 'sd')]['names']:
                    bad += 1
                    where = sorted(frame_index.get(t, []))
                    add('ERROR', 'nivel-frame-no-esta-en-su-hoja',
                        '%s: %s no esta en %s (esta en: %s)' % (n, t, ss, where or 'ninguna'))
        sc = d.get('sheetContainer') or {}
        for k, v in sc.items():
            tx = v.get('texture') if isinstance(v, dict) else None
            if tx and tx not in sheet_names and tx not in {p[:-4] for p in pngs}:
                add('ERROR', 'nivel-sheetContainer-no-existe', '%s: %s' % (n, tx))
        st = d.get('settings') or {}
        bg = st.get('bgImage')
        if bg and (bg + '.png') not in pngs:
            add('ERROR', 'nivel-bgImage-no-existe', '%s: %s' % (n, bg))
        bm = st.get('bgMusic')
        if bm and bm != '0' and bm not in audio_ok:      # '0' = sin musica (LevelCave)
            add('ERROR', 'nivel-bgMusic-no-existe', '%s: %s' % (n, bm))
        snd = d.get('sounds')
        if isinstance(snd, str) and snd and snd not in audio_ok:
            add('ERROR', 'nivel-sounds-no-existe', '%s: %s' % (n, snd))
        lvl_stats[n] = (checked, bad)

    # ---- fuentes
    for p in sorted(res.glob('*.fnt')):
        txt = p.read_text('utf-8', 'replace')
        for f in re.findall(r'file="([^"]+)"', txt):
            if f not in pngs:
                add('ERROR', 'fnt-png-no-existe', '%s -> %s' % (p.name, f))

    stats = dict(pngs=len(pngs), sheets_sd=sum(1 for k in sheets if k[1] == 'sd'),
                 sheets_hd=sum(1 for k in sheets if k[1] == 'hd'),
                 frames=len(frame_index), pngs_sin_plist=len(nosheet), niveles=lvl_stats)
    return issues, stats, nosheet


def render_markdown(issues, stats, nosheet, extra_lines):
    by = collections.Counter(s for s, _, _ in issues)
    codes = collections.defaultdict(list)
    for s, c, m in issues:
        codes[(s, c)].append(m)
    L = ['# Informe de huecos de assets (generado por build_assets.py)', '',
         'Resumen: **%d ERROR**, %d WARN, %d INFO.' % (by['ERROR'], by['WARN'], by['INFO']), '',
         '| dato | valor |', '|---|---|',
         '| PNG en Resources | %d |' % stats['pngs'], '| spritesheets sd / hd | %d / %d |' % (stats['sheets_sd'], stats['sheets_hd']),
         '| nombres de frame distintos | %d |' % stats['frames'], '| PNG sueltos sin plist | %d |' % stats['pngs_sin_plist'], '']
    L.append('Referencias de frames comprobadas por nivel (comprobadas, con error): ' +
             ', '.join('%s %d/%d' % (n, c, b) for n, (c, b) in sorted(stats['niveles'].items())))
    L.append('')
    order = {'ERROR': 0, 'WARN': 1, 'INFO': 2}
    for (s, c), msgs in sorted(codes.items(), key=lambda kv: (order[kv[0][0]], kv[0][1])):
        L.append('## %s `%s` (%d)' % (s, c, len(msgs)))
        for m in sorted(set(msgs))[:40]:
            L.append('- ' + m)
        if len(set(msgs)) > 40:
            L.append('- ... y %d mas (ver mapping/validation.json)' % (len(set(msgs)) - 40))
        L.append('')
    if not issues:
        L.append('Sin hallazgos.'); L.append('')
    L += extra_lines
    return '\n'.join(L)
