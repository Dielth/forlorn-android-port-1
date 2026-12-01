"""Test exhaustivo de ida y vuelta del alfa para texturas RGBA4444 premultiplicadas.

Original (premultiplicado, 4 bits):  c4 <= a4.
Pipeline:  straight8 = round(c4*255/a4) ; a8 = a4*17      (se guarda en PNG)
Motor:     p' = premultiply(straight8, a8)                 (cocos2d-x premultiplica al cargar)
Referencia: p = c4*17  (valor 8 bit del dato original)

Se evalua con dos formulas de premultiplicado (la de cocos2d-x es [E]: de memoria, NO verificada):
  A) (c*(a+1)) >> 8      B) round(c*a/255)
y ademas, si luego la GPU baja a RGBA4444 (calidad Baja): nibble = p' >> 4 (truncado) y round(p'/17).
"""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
import imgio


def run():
    res = {}
    for name, f in (('A (c*(a+1))>>8', lambda c, a: (c * (a + 1)) >> 8),
                    ('B round(c*a/255)', lambda c, a: (c * a + 127) // 255)):
        max_err8 = 0
        bad_trunc = bad_round = total = 0
        worst = None
        for a4 in range(1, 16):
            for c4 in range(0, a4 + 1):
                total += 1
                c8 = int(imgio.LUT4[c4, a4]); a8 = a4 * 17
                p = c4 * 17
                p2 = f(c8, a8)
                e = abs(p2 - p)
                if e > max_err8:
                    max_err8, worst = e, (c4, a4, c8, a8, p, p2)
                if (p2 >> 4) != c4:
                    bad_trunc += 1
                if int(round(p2 / 17)) != c4:
                    bad_round += 1
        res[name] = (total, max_err8, worst, bad_trunc, bad_round)
    return res


if __name__ == '__main__':
    r = run()
    for k, (total, me, worst, bt, br) in r.items():
        print('%-18s combinaciones=%d  error max 8-bit=%d (caso c4,a4,c8,a8,p,p\'=%s)  '
              'no vuelve al nibble original: truncando=%d redondeando=%d' % (k, total, me, worst, bt, br))
    ok = all(v[1] <= 1 for v in r.values())
    print('RESULTADO:', 'OK (error <= 1/255 en ambas formulas)' if ok else 'REVISAR')
    sys.exit(0 if ok else 1)
