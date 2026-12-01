"""Extrae lo descargado dentro del proyecto (solo stdlib). Rechaza rutas absolutas o con '..'."""
import os, shutil, sys, zipfile

base = sys.argv[1]
dl = os.path.join(base, 'work', 'downloads')


def extract(zpath, dest, strip=None, include=None, exclude=None):
    n = 0
    dest = os.path.abspath(dest)
    with zipfile.ZipFile(zpath) as z:
        for info in z.infolist():
            name = info.filename
            if name.startswith('/') or '..' in name.split('/') or ':' in name:
                continue
            rel = name
            if strip:
                if not name.startswith(strip):
                    continue
                rel = name[len(strip):]
            if not rel:
                continue
            top = rel.split('/')[0]
            if include is not None and top not in include and rel not in include:
                continue
            if exclude is not None and top in exclude:
                continue
            target = os.path.abspath(os.path.join(dest, *rel.split('/')))
            if not (target == dest or target.startswith(dest + os.sep)):
                continue
            if name.endswith('/'):
                os.makedirs(target, exist_ok=True)
            else:
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with z.open(info) as src, open(target, 'wb') as out:
                    shutil.copyfileobj(src, out)
                n += 1
    return n


sdk = os.path.join(base, 'work', 'android-sdk')
tmp = os.path.join(sdk, '_cmdtmp')
os.makedirs(tmp, exist_ok=True)
n = extract(os.path.join(dl, 'cmdline.zip'), tmp)
latest = os.path.join(sdk, 'cmdline-tools', 'latest')
if os.path.exists(latest):
    shutil.rmtree(latest)
os.makedirs(os.path.dirname(latest), exist_ok=True)
shutil.move(os.path.join(tmp, 'cmdline-tools'), latest)
shutil.rmtree(tmp)
print('cmdline-tools:', n, 'archivos ->', latest)

n = extract(os.path.join(dl, 'gradle-8.14.3-bin.zip'), os.path.join(base, 'work'))
print('gradle:', n, 'archivos ->', os.path.join(base, 'work', 'gradle-8.14.3'))

eng = os.path.join(base, 'game', 'third_party', 'cocos2d-x')
os.makedirs(eng, exist_ok=True)
n = extract(os.path.join(dl, 'cocos2d-x-4.0.zip'), eng, strip='cocos2d-x-cocos2d-x-4.0/', exclude={'tests', 'docs'})
print('cocos2d-x 4.0 (sin tests/docs):', n, 'archivos ->', eng)

ext = os.path.join(eng, 'external')
n = extract(os.path.join(dl, '3rdparty-metal-support-22.zip'), ext, strip='cocos2d-x-3rd-party-libs-bin-metal-support-22/')
print('libs de terceros:', n, 'archivos ->', ext)
