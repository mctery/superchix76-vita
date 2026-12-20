import hashlib
got = {}
def f(a):
    if gword(a(2)) == 24: n = gword(a(1) + 8); got[hashlib.md5(gbytes(gword(a(1) + 12), n)).hexdigest()] = n
def m(a):
    if a(5) == 24: n = 3 * a(1); got[hashlib.md5(gbytes(gword(a(4) + 12), n)).hexdigest()] = n
on('462bc0', f); on('464450', m)
def save():
    open(ROOT + '/port/tmp/%s.pixels' % os.path.basename(A.snap).split('.')[0], 'w').write('\n'.join('%s %d' % k for k in got.items()))
after.append(save)
