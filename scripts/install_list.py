# install_list.py <cab folder> <game folder> <out.h>: the list the port installs the game from on the Vita (src/port/install.cpp).
# Reads the InstallShield 6 cabinets of the CD (data1.hdr, dataN.cab), finds for each file of the game folder (laid out as
# ux0:data/SuperChix76/) the file in the cabinet with the same contents, and writes its index, name, size and SHA-256.
# The list holds no game data. The disc image (.cue, .bin, .iso) and what the port writes are left out.
import hashlib, os, struct, sys, zlib

src, folder, out = sys.argv[1:4]
H = open(os.path.join(src, 'data1.hdr'), 'rb').read()
u32 = lambda b, o: struct.unpack_from('<I', b, o)[0]
u16 = lambda b, o: struct.unpack_from('<H', b, o)[0]
assert H[:4] == b'ISc(' and (u32(H, 4) >> 12) & 0xf == 6
cd = u32(H, 12); D = cd + u32(H, cd + 0x0c); nfile = u32(H, cd + 0x28); fto2 = u32(H, cd + 0x2c)
cabs = {}
def cab(v):
    if v not in cabs: cabs[v] = open(os.path.join(src, f'data{v}.cab'), 'rb').read()
    return cabs[v]
def vol(c):
    f = struct.unpack_from('<16I', cab(c), 20)
    return dict(first=f[2], last=f[3], fo=f[4], lo=f[10], lcmp=f[14])
def entry(i):
    p = D + fto2 + i * 0x57
    return dict(flags=u16(H, p), exp=u32(H, p + 2), cmp=u32(H, p + 10), off=u32(H, p + 18), md5=H[p + 26:p + 42],
                name=u32(H, p + 58), link=u32(H, p + 76), lf=H[p + 84], vol=u16(H, p + 85))
def contents(i):           # as scripts/iscab6.py, which unpacked original/game/
    s = i
    while entry(s)['lf'] & 1: s = entry(s)['link']
    e = entry(s); need = e['cmp'] if e['flags'] & 4 else e['exp']; buf = b''; c = e['vol']; o = e['off']
    while len(buf) < need:
        b = cab(c); h = vol(c)
        if c != e['vol']: o = h['lo'] if h['last'] == s else h['fo'] if h['first'] == s else 0x200
        take = min(need - len(buf), len(b) - o)
        if c == e['vol'] and h['last'] == s and h['lcmp'] and h['lo'] == e['off']: take = min(take, h['lcmp'])
        buf += b[o:o + take]; c += 1
    if e['flags'] & 2: buf = bytes((((x ^ 0xd5) >> 2 | ((x ^ 0xd5) << 6) & 0xff) - k % 0x47) & 0xff for k, x in enumerate(buf))
    if e['flags'] & 4:
        r, q = [], 0
        while q + 2 <= len(buf):
            n = u16(buf, q); q += 2; r.append(zlib.decompressobj(-15).decompress(buf[q:q + n] + b'\0')); q += n
        buf = b''.join(r)
    assert len(buf) == e['exp'] and hashlib.md5(buf).digest() == e['md5'], i
    return buf

byhash = {}
for i in range(nfile):
    e = entry(i)
    if e['flags'] & 8 or not e['name'] or not e['off']: continue
    byhash.setdefault(hashlib.sha256(contents(i)).hexdigest(), i)
skip = ('sc76.log', 'sc76.cfg', 'input.txt', 'registry.txt', 'sc76.gcov')
rows = []
for root, dirs, files in os.walk(folder):
    rel = os.path.relpath(root, folder)
    if rel.split(os.sep)[0] in ('windows', 'disc'): continue
    for f in files:
        path = f if rel == '.' else os.path.join(rel, f).replace(os.sep, '/')
        if f.startswith('.') or path in skip or path.lower().endswith(('.cue', '.iso')): continue
        data = open(os.path.join(root, f), 'rb').read(); h = hashlib.sha256(data).hexdigest()
        if h not in byhash and '/' not in path and path.lower().endswith('.bin') and len(data) > 1 << 24: continue   # the CD image
        if h not in byhash: sys.exit(f'{path}: not in the cabinets')
        rows.append((path, byhash[h], len(data), h))
rows.sort(key=lambda r: (r[0] == 'HotChix2.exe', r[0].lower()))       # the program last: an interrupted install starts again
with open(out, 'w') as o:
    o.write('// Made by scripts/install_list.py from the cabinets of the CD: the files of the game folder, with their index in data1.hdr,\n'
            '// their size and SHA-256. No game data.\n#pragma once\n\nstruct InstallFile { const char* path; unsigned index, size; const char* sha256; };\n\n'
            'static const InstallFile InstallFiles[] =\n{\n')
    for path, i, size, h in rows: o.write(f'    {{ "{path}", {i}, {size}, "{h}" }},\n')
    o.write('};\n')
print(f'{len(rows)} files, {sum(r[2] for r in rows)} bytes')
