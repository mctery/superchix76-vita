# Extract an InstallShield 6 cabinet set (data1.hdr + dataN.cab). Read-only on the input; names are sanitised.
import struct, sys, os, zlib, hashlib
src, out = sys.argv[1:3]
H = open(os.path.join(src, 'data1.hdr'), 'rb').read()
u32 = lambda b, o: struct.unpack_from('<I', b, o)[0]
u16 = lambda b, o: struct.unpack_from('<H', b, o)[0]
assert H[:4] == b'ISc('
ver = u32(H, 4); major = (ver >> 12) & 0xf
cd = u32(H, 12)                       # cab descriptor offset
D = cd + u32(H, cd + 0x0c)            # file table
ndir, nfile = u32(H, cd + 0x1c), u32(H, cd + 0x28)
fto2 = u32(H, cd + 0x2c)              # file descriptors (v6+)
cstr = lambda o: H[o:H.index(b'\0', o)].decode('latin-1')
dirs = [cstr(D + u32(H, D + 4 * i)) for i in range(ndir)]
print('version', hex(ver), 'major', major, 'dirs', ndir, 'files', nfile)
cabs = {}
def cab(v):
    if v not in cabs: cabs[v] = open(os.path.join(src, f'data{v}.cab'), 'rb').read()
    return cabs[v]
def vol(c):  # volume header (v6): data_offset, first/last file index, then split-file info, 64-bit sizes
    f = struct.unpack_from('<16I', cab(c), 20)
    return dict(data=f[0], first=f[2], last=f[3], fo=f[4], fexp=f[6], fcmp=f[8], lo=f[10], lexp=f[12], lcmp=f[14])
ok = bad = skip = 0; rows = []
for i in range(nfile):
    p = D + fto2 + i * 0x57
    flags, exp, cmp_, off = u16(H, p), u32(H, p + 2), u32(H, p + 10), u32(H, p + 18)
    md5 = H[p + 26:p + 42]; name_o, di = u32(H, p + 58), u16(H, p + 62); link = u32(H, p + 76); lf = H[p + 84]; v = u16(H, p + 85)
    if flags & 8 or not name_o or not off: skip += 1; continue
    name, d = cstr(D + name_o), dirs[di] if di < ndir else ''
    s = i                             # A file equal to another one is stored once: follow the links to the stored copy.
    while H[D + fto2 + s * 0x57 + 84] & 1: s = u32(H, D + fto2 + s * 0x57 + 76)
    if s != i:
        p = D + fto2 + s * 0x57
        flags, exp, cmp_, off = u16(H, p), u32(H, p + 2), u32(H, p + 10), u32(H, p + 18); md5 = H[p + 26:p + 42]; v = u16(H, p + 85)
    need = cmp_ if flags & 4 else exp; buf = b''; c = v; o = off
    while len(buf) < need:
        b = cab(c); h = vol(c)
        if c != v: o = h['lo'] if h['last'] == s else h['fo'] if h['first'] == s else 0x200
        take = min(need - len(buf), len(b) - o)
        if c == v and h['last'] == s and h['lcmp'] and h['lo'] == off: take = min(take, h['lcmp'])
        buf += b[o:o + take]; c += 1
        if len(buf) < need and not os.path.exists(os.path.join(src, f'data{c}.cab')): break
    if flags & 2: buf = bytes((((x ^ 0xd5) >> 2 | ((x ^ 0xd5) << 6) & 0xff) - k % 0x47) & 0xff for k, x in enumerate(buf))
    if flags & 4:
        r, q = [], 0
        try:
            while q + 2 <= len(buf):
                n = u16(buf, q); q += 2; r.append(zlib.decompressobj(-15).decompress(buf[q:q + n] + b'\0')); q += n
        except zlib.error as e: print('zlib', name, e)
        data = b''.join(r)
    else: data = buf
    good = len(data) == exp and hashlib.md5(data).digest() == md5
    ok += good; bad += not good
    rows.append((d, name, exp, 'ok' if good else f'BAD got {len(data)}'))
    top = f'_dir{di}/' if not d or d.startswith('<') else ''
    parts = [x for x in (top + d.replace('\\', '/') + '/' + name).split('/') if x not in ('', '.', '..')]
    t = os.path.join(out, *parts); os.makedirs(os.path.dirname(t), exist_ok=True); 
    while os.path.exists(t) and open(t, 'rb').read() != data: t += f'.file{i}'
    open(t, 'wb').write(data)
for r in sorted(rows): print(r[3].ljust(8), str(r[2]).rjust(9), (r[0] + '\\' if r[0] else '') + r[1])
print('extracted ok', ok, 'bad', bad, 'skipped', skip)
