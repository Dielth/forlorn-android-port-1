#!/usr/bin/env python
"""Forlorn 1.9c: IPA -> paquete de assets sin .pvr.ccz (PNG + OGG), un solo comando.

Uso (con el venv del proyecto):
  work\\venv\\Scripts\\python.exe assets_pipeline\\build_assets.py --clean

Entrada : original/Forlorn_1.9c.ipa (solo lectura)
Salida  : personal/textures_png/Resources/   (espejo del arbol de referencia, PC)
          personal/mapping/*.json            (mapeos y manifiesto con SHA-256)
          personal/android_assets/forlorn_tex.pak
          docs/ASSET_GAP_REPORT.md
NO DISTRIBUIBLE: contiene assets originales.
"""
import argparse
import hashlib
import json
import os
import plistlib
import re
import shutil
import sys
import tempfile
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import audio
import imgio
import pak
import validate
from PIL import Image

DEFAULT_FFMPEG = 'ffmpeg'   # o pasa --ffmpeg / variable FFMPEG
SKIP = {'Info.plist', 'Entitlements.plist', 'ResourceRules.plist', 'CodeResources', 'PkgInfo',
        'embedded.mobileprovision', 'Forlorn', 'iTunesArtwork'}
ICONS = re.compile(r'^(Icon.*|iTunesArtwork)\.png$')
LOOP_OR_SONG = re.compile(r'^(loop_|song_)')


def sha256(b):
    return hashlib.sha256(b).hexdigest()


def write_png(path, rgba):
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(rgba, 'RGBA').save(path, compress_level=9)


def main():
    ap = argparse.ArgumentParser()
    base = Path(__file__).resolve().parent.parent
    ap.add_argument('--ipa', default=str(base / 'original' / 'Forlorn_1.9c.ipa'))
    ap.add_argument('--out', default=str(base / 'personal'))
    ap.add_argument('--docs', default=str(base / 'docs'))
    ap.add_argument('--ffmpeg', default=os.environ.get('FFMPEG', DEFAULT_FFMPEG))
    ap.add_argument('--tmp', default=str(base / 'work' / 'pipeline_tmp'))
    ap.add_argument('--clean', action='store_true', help='borra textures_png/, mapping/ y android_assets/ de la salida')
    ap.add_argument('--no-audio', action='store_true')
    a = ap.parse_args()
    t0 = time.time()

    out = Path(a.out).resolve()
    if base.resolve() not in out.parents and out != base.resolve():
        sys.exit('--out debe estar dentro de la carpeta del proyecto')
    res = out / 'textures_png' / 'Resources'
    mapdir = out / 'mapping'
    andr = out / 'android_assets'
    if a.clean:
        for d in (out / 'textures_png', mapdir, andr):
            if d.exists():
                shutil.rmtree(d)
    for d in (res, mapdir, andr):
        d.mkdir(parents=True, exist_ok=True)
    for sub in ('levels', 'particles', 'data', 'sfx', 'songs', 'icons'):
        (res / sub).mkdir(exist_ok=True)

    errors, texmap, audiomap, manifest = [], {}, {}, {}
    zf = zipfile.ZipFile(a.ipa)
    prefix = next(n for n in zf.namelist() if re.match(r'^Payload/[^/]+\.app/$', n))
    files = {Path(n).name: n for n in zf.namelist()
             if n.startswith(prefix) and not n.endswith('/') and '/' not in n[len(prefix):]}
    print('IPA: %d archivos en el bundle' % len(files))

    # ---------------------------------------------------------- texturas .pvr.ccz -> PNG
    n_tex = 0
    for name in sorted(files):
        if not name.endswith('.pvr.ccz'):
            continue
        stem = name[:-len('.pvr.ccz')]
        try:
            r = imgio.decode_pvr_ccz(zf.read(files[name]))
            write_png(res / (stem + '.png'), r['rgba'])
            texmap[name] = dict(png=stem + '.png', w=r['w'], h=r['h'], src_format=r['fmt'],
                                src_alpha='premultiplicado' if r['premult'] else 'recto',
                                strict_violation_ratio=round(r['viol'], 6),
                                tier='hd' if stem.endswith('-hd') else 'sd')
            n_tex += 1
        except Exception as e:
            errors.append('textura %s: %s' % (name, e))
    print('texturas ccz -> png: %d' % n_tex)

    # ---------------------------------------------------------- PNG CgBI -> PNG estandar
    n_png = 0
    for name in sorted(files):
        if not name.endswith('.png'):
            continue
        dst = res / ('icons' if ICONS.match(name) else '.') / name
        if (res / name).exists() and dst.parent == res:
            errors.append('colision de nombre PNG: %s' % name); continue
        try:
            raw = zf.read(files[name])
            rgba = imgio.decode_cgbi(raw) if imgio.is_cgbi(raw) else \
                __import__('numpy').array(Image.open(__import__('io').BytesIO(raw)).convert('RGBA'))
            write_png(dst, rgba)
            texmap[name] = dict(png=str(dst.relative_to(res)).replace('\\', '/'), w=rgba.shape[1], h=rgba.shape[0],
                                src_format='PNG-CgBI' if imgio.is_cgbi(raw) else 'PNG',
                                src_alpha='premultiplicado->recto', tier='hd' if name.endswith('-hd.png') else 'sd')
            n_png += 1
        except Exception as e:
            errors.append('png %s: %s' % (name, e))
    print('png CgBI -> png estandar: %d' % n_png)

    # ---------------------------------------------------------- plists
    cnt = dict(sheet=0, particle=0, level=0, data=0)
    for name in sorted(files):
        if not name.endswith('.plist') or name in SKIP:
            continue
        try:
            d = plistlib.loads(zf.read(files[name]))
            if isinstance(d, dict) and 'frames' in d and 'metadata' in d:
                for k in ('textureFileName', 'realTextureFileName'):
                    v = d['metadata'].get(k)
                    if isinstance(v, str) and v.endswith('.pvr.ccz'):
                        d['metadata'][k] = v[:-len('.pvr.ccz')] + '.png'
                kind, dst = 'sheet', res / name
            elif isinstance(d, dict) and ('maxParticles' in d or 'emitterType' in d):
                kind, dst = 'particle', res / 'particles' / name
            elif re.match(r'^Level\w*\.plist$', name):
                kind, dst = 'level', res / 'levels' / name
            else:
                kind, dst = 'data', res / 'data' / name
            dst.write_bytes(plistlib.dumps(d, fmt=plistlib.FMT_XML, sort_keys=False))
            cnt[kind] += 1
        except Exception as e:
            errors.append('plist %s: %s' % (name, e))
    print('plists:', cnt)

    # ---------------------------------------------------------- fuentes
    n_fnt = 0
    for name in sorted(files):
        if name.endswith('.fnt'):
            (res / name).write_bytes(zf.read(files[name])); n_fnt += 1
    print('fuentes .fnt: %d' % n_fnt)

    # ---------------------------------------------------------- audio
    audio_names, mp3_names = set(), set()
    audio_cand = [n for n in sorted(files) if n.endswith(('.caf', '.mp3'))]
    if not a.no_audio:
        tmp = Path(a.tmp); tmp.mkdir(parents=True, exist_ok=True)
        for name in audio_cand:
            data = zf.read(files[name])
            kind = audio.sniff(data)
            stem = name.rsplit('.', 1)[0]
            sub = 'songs' if (LOOP_OR_SONG.match(name) or kind == 'mp3') else 'sfx'
            try:
                if kind == 'mp3':
                    (res / sub / name).write_bytes(data)       # sin recompresion
                    audiomap[name] = dict(container='mp3', out='%s/%s' % (sub, name), recompressed=False)
                    mp3_names.add(name)
                elif kind in ('caf', 'aiff', 'aifc'):
                    src = tmp / ('src_' + name + '.' + {'caf': 'caf', 'aiff': 'aiff', 'aifc': 'aifc'}[kind])
                    src.write_bytes(data)
                    dst = res / sub / (stem + '.ogg')
                    audio.convert_to_ogg(a.ffmpeg, src, dst)
                    info = audio.analyze(a.ffmpeg, src, dst)
                    info.update(container=kind, out='%s/%s.ogg' % (sub, stem), recompressed=True)
                    audiomap[name] = info
                    audio_names.add(name)
                else:
                    errors.append('audio %s: contenedor desconocido' % name)
            except Exception as e:
                errors.append('audio %s: %s' % (name, e))
        shutil.rmtree(tmp, ignore_errors=True)
        print('audio: %d convertidos a ogg, %d mp3 copiados' % (len(audio_names), len(mp3_names)))

    # ---------------------------------------------------------- validacion
    issues, stats, nosheet = validate.run(res, audio_names, mp3_names)
    n_err = sum(1 for s, _, _ in issues if s == 'ERROR')
    audio_lines = []
    if audiomap:
        bad_len = [(n, v['delta_samples']) for n, v in audiomap.items()
                   if v.get('recompressed') and v['delta_samples'] != 0]
        loops = {n: v for n, v in audiomap.items() if LOOP_OR_SONG.match(n) and v.get('recompressed')}
        audio_lines = ['## Audio', '',
                       'Convertidos a OGG: %d. Duracion declarada por el OGG (granulepos) distinta de la fuente: %s. '
                       '(ffmpeg al decodificar anade relleno en la ultima trama; no cuenta.)'
                       % (len(audio_names), bad_len or 'ninguna'), '',
                       'Bucles/canciones convertidos (cociente de salto de empalme: ~1 = enlaza como muestras vecinas; >>1 = click probable):', '']
        for n, v in sorted(loops.items()):
            audio_lines.append('- %s: fuente %.2f, ogg %.2f, delta muestras %d' % (n, v['src_jump'], v['ogg_jump'], v['delta_samples']))
        audio_lines += ['', 'MP3 copiados sin recompresion (los huecos de bucle del codificador MP3 NO se midieron aqui): %s'
                        % ', '.join(sorted(mp3_names)), '']
    gap_md = validate.render_markdown(issues, stats, nosheet, audio_lines)
    Path(a.docs).mkdir(parents=True, exist_ok=True)
    (Path(a.docs) / 'ASSET_GAP_REPORT.md').write_text(gap_md, encoding='utf-8')
    (mapdir / 'validation.json').write_text(json.dumps(
        dict(issues=issues, stats={k: v for k, v in stats.items()}, pngs_sin_plist=nosheet), indent=1), encoding='utf-8')
    print('validacion: %d ERROR, %d WARN, %d INFO' % (
        n_err, sum(1 for s, _, _ in issues if s == 'WARN'), sum(1 for s, _, _ in issues if s == 'INFO')))

    # ---------------------------------------------------------- pak Android (texturas + plists de hojas + fuentes)
    pak_files = []
    for p in sorted(res.glob('*')):
        if p.is_file() and p.suffix in ('.png', '.plist', '.fnt'):
            pak_files.append((p.name, p.read_bytes()))
    info = pak.build(pak_files, andr / 'forlorn_tex.pak')
    # datos NO graficos que el motor lee como assets sueltos del APK (niveles, datos, particulas, audio)
    for sub in ('levels', 'data', 'particles', 'sfx', 'songs'):
        src = res / sub
        if src.is_dir():
            shutil.copytree(src, andr / sub, dirs_exist_ok=True)
    back = pak.read_all(andr / 'forlorn_tex.pak')
    ok_pak = len(back) == len(pak_files) and all(back[n] == d for n, d in pak_files)
    if not ok_pak:
        errors.append('pak: lectura de vuelta NO coincide')
    print('pak: %d archivos, %.1f MB, verificacion de lectura+CRC: %s' % (info['count'], info['bytes'] / 1048576, 'OK' if ok_pak else 'FALLO'))

    # ---------------------------------------------------------- manifiesto
    for p in sorted(out.rglob('*')):
        if p.is_file() and mapdir not in p.parents:
            manifest[str(p.relative_to(out)).replace('\\', '/')] = dict(size=p.stat().st_size, sha256=sha256(p.read_bytes()))
    (mapdir / 'texture_map.json').write_text(json.dumps(texmap, indent=1, sort_keys=True), encoding='utf-8')
    (mapdir / 'audio_map.json').write_text(json.dumps(audiomap, indent=1, sort_keys=True), encoding='utf-8')
    (mapdir / 'manifest.json').write_text(json.dumps(
        dict(ipa_sha256=sha256(Path(a.ipa).read_bytes()), files=manifest, errors=errors), indent=1, sort_keys=True), encoding='utf-8')
    print('manifiesto: %d archivos' % len(manifest))
    print('errores de build: %d' % len(errors))
    for e in errors[:30]:
        print('  ERROR', e)
    print('tiempo: %.1fs' % (time.time() - t0))
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
