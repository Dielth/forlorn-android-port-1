"""Audio del pipeline Forlorn: deteccion por contenido, conversion a OGG y metricas de bucle."""
import re
import subprocess

import numpy as np


def sniff(data):
    """Contenedor real por contenido (la extension .caf miente en 8 archivos)."""
    if data[:4] == b'caff':
        return 'caf'
    if data[:4] == b'FORM' and data[8:12] == b'AIFF':
        return 'aiff'
    if data[:4] == b'FORM' and data[8:12] == b'AIFC':
        return 'aifc'
    if data[:3] == b'ID3' or (len(data) > 2 and data[0] == 0xFF and (data[1] & 0xE0) == 0xE0):
        return 'mp3'
    return 'desconocido'


def _run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, **kw)


def convert_to_ogg(ffmpeg, src, dst, quality=7):
    """src/dst: rutas. Salida determinista (bitexact), sin metadatos."""
    r = _run([ffmpeg, '-y', '-v', 'error', '-i', str(src), '-vn', '-map_metadata', '-1',
              '-fflags', '+bitexact', '-flags:a', '+bitexact',
              '-c:a', 'libvorbis', '-q:a', str(quality), str(dst)])
    if r.returncode != 0 or not dst.exists():
        raise RuntimeError('ffmpeg fallo: ' + r.stderr.decode('utf-8', 'replace')[-300:])


def probe(ffmpeg, path):
    """(rate, channels) leyendo la linea 'Audio:' de ffmpeg -i."""
    r = _run([ffmpeg, '-hide_banner', '-i', str(path)])
    m = re.search(r'Audio: (\w+).*?, (\d+) Hz, (mono|stereo|\d+ channels?)', r.stderr.decode('utf-8', 'replace'))
    if not m:
        raise RuntimeError('no se pudo leer el audio de %s' % path)
    ch = {'mono': 1, 'stereo': 2}.get(m.group(3)) or int(m.group(3).split()[0])
    return int(m.group(2)), ch, m.group(1)


def decode_pcm(ffmpeg, path):
    rate, ch, codec = probe(ffmpeg, path)
    r = _run([ffmpeg, '-v', 'error', '-i', str(path), '-f', 's16le', '-acodec', 'pcm_s16le', '-'])
    if r.returncode != 0:
        raise RuntimeError('decodificacion fallo: ' + r.stderr.decode('utf-8', 'replace')[-200:])
    pcm = np.frombuffer(r.stdout, '<i2')
    pcm = pcm[:len(pcm) // ch * ch].reshape(-1, ch)
    return pcm, rate, ch, codec


def boundary_jump(pcm):
    """Cociente salto_de_empalme / diferencia_tipica_entre_muestras_vecinas (por canal, el peor).
    ~1 => el final enlaza con el inicio como cualquier par de muestras vecinas; >>1 => click probable."""
    x = pcm.astype(np.float64)
    tail = x[-4000:]
    typical = np.abs(np.diff(tail, axis=0)).mean(axis=0) + 1.0
    jump = np.abs(x[0] - x[-1])
    return float((jump / typical).max())


def ogg_last_granule(path):
    """Duracion declarada por el OGG (granulepos de la ultima pagina), en muestras.
    ffmpeg, al DECODIFICAR, emite relleno extra en la ultima trama (p. ej. +960); la duracion real
    que respetan libvorbisfile/stb_vorbis es esta."""
    import struct
    d = open(path, 'rb').read()
    i = d.rfind(b'OggS')
    return struct.unpack('<q', d[i + 6:i + 14])[0]


def analyze(ffmpeg, src, ogg):
    a, ra, ca, codec_a = decode_pcm(ffmpeg, src)
    b, rb, cb, codec_b = decode_pcm(ffmpeg, ogg)
    g = ogg_last_granule(ogg)
    b = b[:g]                                   # recorta al largo declarado
    return dict(src_codec=codec_a, rate=ra, channels=ca, src_samples=int(len(a)), ogg_granule=int(g),
                delta_samples=int(g - len(a)), rate_ok=(ra == rb and ca == cb),
                src_jump=round(boundary_jump(a), 2), ogg_jump=round(boundary_jump(b), 2),
                src_peak=int(np.abs(a).max()), ogg_peak=int(np.abs(b).max()))
