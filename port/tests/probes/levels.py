# What the game hands to the graphics: a hash of each picture level, in order; and what 0x462bc0 and 0x454be0 make.
import hashlib
got = []
SZ = {8: 1, 16: 2, 24: 3, 32: 4}
def l(a):
    d = a(3); w, h, bits = gword(d + 8), gword(d + 12), gword(d + 16)
    for i in range(min(8, gword(d + 36))):
        if w >> i and h >> i: got.append('texture %dx%d level %d %s' % (w, h, i, hashlib.md5(gbytes(gword(d + 40 + 4 * i), (w >> i) * (h >> i) * SZ[bits])).hexdigest()))
on('did3d::LoadTexture', l)
def f(a): n = gword(a(1) + 8); got.append('convert %d bits %d bytes %s' % (gword(a(2)), n, hashlib.md5(gbytes(gword(a(1) + 12), n)).hexdigest()))
on('462bc0', f)
def h(a):
    n = a(1) * gword(a(3)) // 8; got.append('count %d bits %d pixels %s' % (gword(a(3)), a(1), hashlib.md5(gbytes(gword(a(2) + 12), n)).hexdigest()))
on('463e10', h)
def m(a): n = 3 * a(1); got.append('mask %d pixels %s from %s' % (a(1), hashlib.md5(gbytes(gword(a(2) + 12), 4 * a(1))).hexdigest(), hashlib.md5(gbytes(gword(a(4) + 12), n)).hexdigest()))
on('464450', m)
after.append(lambda: open(A.save.replace('.num', '.levels'), 'w').write('\n'.join(got) + '\n'))
