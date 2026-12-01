import sys, os, struct, subprocess
import numpy as np
base, ff = sys.argv[1], sys.argv[2]
res = os.path.join(base, 'personal', 'textures_png', 'Resources')
tmp = os.path.join(base, 'work', 'pipeline_tmp')

def last_granule(path):
    d = open(path, 'rb').read()
    i = d.rfind(b'OggS')
    return struct.unpack('<q', d[i + 6:i + 14])[0]

def first_audio_granule(path):
    d = open(path, 'rb').read(); pos = 0; gs = []
    while True:
        i = d.find(b'OggS', pos)
        if i < 0 or len(gs) > 4: break
        gs.append(struct.unpack('<q', d[i + 6:i + 14])[0]); pos = i + 4
    return gs

N = 848512
print('granulepos final de loop_08.ogg (build actual):', last_granule(os.path.join(res, 'songs', 'loop_08.ogg')), ' fuente=%d  ffmpeg-decode=%d' % (N, 849472))
print('primeros granulepos:', first_audio_granule(os.path.join(res, 'songs', 'loop_08.ogg')))

src = os.path.join(tmp, 'loop_08.caf')
def enc(extra, name):
    out = os.path.join(tmp, name)
    cmd = [ff, '-y', '-v', 'error', '-i', src] + extra + ['-vn', '-map_metadata', '-1', '-fflags', '+bitexact', '-flags:a', '+bitexact', '-c:a', 'libvorbis', '-q:a', '7', out]
    subprocess.run(cmd, check=True)
    r = subprocess.run([ff, '-v', 'error', '-i', out, '-f', 's16le', '-ac', '2', '-'], capture_output=True)
    n = len(r.stdout) // 4
    return n, last_granule(out)
print('atrim end_sample=N       -> muestras decodificadas, granule final:', enc(['-af', 'atrim=end_sample=%d' % N], 't1.ogg'))
print('sin filtro (referencia)  ->', enc([], 't0.ogg'))
