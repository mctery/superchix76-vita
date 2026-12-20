seenPairs = collections.Counter(); pixels = collections.Counter()
def f(a):
    i = tuple(gword(a(2) + 4 * k) for k in range(5)); o = tuple(gword(a(4) + 4 * k) for k in range(5)); n = gword(a(1) + 8)
    k = '%s -> %s' % (' '.join('%x' % v for v in i), ' '.join('%x' % v for v in o)); seenPairs[k] += 1; pixels[k] += n // max(1, i[0] // 8)
on('462bc0', f)
h = collections.Counter(); hp = collections.Counter()
def g(a):
    k = 'histogram ' + ' '.join('%x' % gword(a(3) + 4 * j) for j in range(5)); h[k] += 1; hp[k] += a(1)
on('463e10', g)
def m(a):
    k = 'mask %s from bits %d mask %x' % (' '.join('%x' % gword(a(3) + 4 * j) for j in range(5)), a(5), a(6)); h[k] += 1; hp[k] += a(1)
on('464450', m)
t = collections.Counter(); tb = collections.Counter()
def l(a):
    d = a(3); k = 'LoadTexture %dx%d flags %x format %s levels %d' % (gword(d + 8), gword(d + 12), gword(d + 4), ' '.join('%x' % gword(d + 16 + 4 * j) for j in range(5)), gword(d + 36)); t[k] += 1
on('did3d::LoadTexture', l)
def p(a): k = '462d40 palette'; h[k] += 1
on('462d40', p)
def show():
    for k, v in seenPairs.most_common(): print('%4d calls %9d pixels  %s' % (v, pixels[k], k))
    for k, v in h.most_common(): print('%4d calls %9d pixels  %s' % (v, hp[k], k))
    for k, v in t.most_common(): print('%4d x %s' % (v, k))
after.append(show)
