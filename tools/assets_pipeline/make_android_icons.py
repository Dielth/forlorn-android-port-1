"""Genera los iconos de Android desde el PNG original (solo redimensiona / recorta; no repinta).
Uso: work\\venv\\Scripts\\python.exe assets_pipeline\\make_android_icons.py
Salida: android/app/src/main/res/... y android/app/src/main/ic_launcher-playstore.png
"""
import os
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'png size-for-android-win', 'forlorn-max-quality-icon.png')
RES = os.path.join(ROOT, 'android', 'app', 'src', 'main', 'res')
MAIN = os.path.dirname(RES)

DENS = {'mdpi': 1.0, 'hdpi': 1.5, 'xhdpi': 2.0, 'xxhdpi': 3.0, 'xxxhdpi': 4.0}
INSET = 0.08             # fraccion del lado que se recorta (borde oscuro + esquinas transparentes del arte)
SAFE = 72.0 / 108.0      # el arte ocupa 72 dp de 108: llena justo el area visible de la mascara (circulo/squircle); el resto es el fondo

src = Image.open(SRC).convert('RGBA')
W = src.size[0]
m = int(round(W * INSET))
inner = src.crop((m, m, W - m, W - m))                      # solo recorte: arte sin el marco redondeado


def out(path, im):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path, optimize=True)
    print(path.replace(ROOT + os.sep, ''), im.size)


# color de fondo del adaptive icon: media del borde interior del arte (para que el anillo exterior case con el degradado)
edge = []
w = inner.size[0]
for t in range(0, 6):
    for i in range(0, w, 7):
        for (x, y) in ((i, t), (i, w - 1 - t), (t, i), (w - 1 - t, i)):
            edge.append(inner.getpixel((x, y))[:3])
bg = tuple(int(sum(c[k] for c in edge) / len(edge)) for k in range(3))
hexbg = '#%02X%02X%02X' % bg
print('fondo', hexbg)

for d, s in DENS.items():
    # --- legacy (48 dp): el arte original completo, con sus esquinas redondeadas
    px = int(round(48 * s))
    out(os.path.join(RES, 'mipmap-' + d, 'ic_launcher.png'), src.resize((px, px), Image.LANCZOS))
    # --- legacy redondo: recorte circular del arte interior
    big = inner.resize((px * 4, px * 4), Image.LANCZOS)
    mask = Image.new('L', big.size, 0)
    ImageDraw.Draw(mask).ellipse((0, 0, big.size[0] - 1, big.size[1] - 1), fill=255)
    big.putalpha(mask)
    out(os.path.join(RES, 'mipmap-' + d, 'ic_launcher_round.png'), big.resize((px, px), Image.LANCZOS))
    # --- adaptive foreground (108 dp): el arte interior centrado a 66 dp, resto transparente
    cv = int(round(108 * s))
    art = int(round(cv * SAFE))
    fg = Image.new('RGBA', (cv, cv), (0, 0, 0, 0))
    fg.alpha_composite(inner.resize((art, art), Image.LANCZOS), ((cv - art) // 2, (cv - art) // 2))
    out(os.path.join(RES, 'mipmap-' + d, 'ic_launcher_foreground.png'), fg)

# Play Store
out(os.path.join(MAIN, 'ic_launcher-playstore.png'), src.resize((512, 512), Image.LANCZOS))

# XML
def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    print(path.replace(ROOT + os.sep, ''))

adaptive = '''<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@color/ic_launcher_background" />
    <foreground android:drawable="@mipmap/ic_launcher_foreground" />
</adaptive-icon>
'''
write(os.path.join(RES, 'mipmap-anydpi-v26', 'ic_launcher.xml'), adaptive)
write(os.path.join(RES, 'mipmap-anydpi-v26', 'ic_launcher_round.xml'), adaptive)
write(os.path.join(RES, 'values', 'ic_launcher_background.xml'),
      '<?xml version="1.0" encoding="utf-8"?>\n<resources>\n    <color name="ic_launcher_background">%s</color>\n</resources>\n' % hexbg)
