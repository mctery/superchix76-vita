# racefunctions.py <folder of .gcda files>: the translated functions with floating point code that ran, as addresses; those of the C
# library (from 0x49e000 on) and the native ones are left out. The files hold one record for each function: a hash of its name, counts.
import glob, os, re, struct, sys
Table = []
for i in range(256):
    c = i << 24
    for _ in range(8): c = ((c << 1) ^ 0x04c11db7 if c & 0x80000000 else c << 1) & 0xffffffff
    Table.append(c)
def name_hash(name):
    c = 0
    for b in name.encode() + b'\0': c = (c << 8) & 0xffffffff ^ Table[c >> 24 ^ b]
    return c & 0x7fffffff
def counts(path):
    d = open(path, 'rb').read(); at = 16; best = {}; current = None
    while at + 8 <= len(d):
        tag, size = struct.unpack_from('<Ii', d, at); at += 8
        if not tag: break
        if tag == 0x01000000 and size > 0: current = struct.unpack_from('<I', d, at)[0]; best[current] = 0
        elif tag == 0x01a10000 and size > 0: best[current] = max(struct.unpack_from('<%dQ' % (size // 8), d, at))
        at += max(size, 0)
    return best
native = set(re.findall(r'0x([0-9a-f]{6})', re.search(r'NATIVE = (.*?)\]\}', open('generate_sc76.py').read(), re.S)[1]))
found = []
for source in sorted(glob.glob('generated/sc76/sc76.00*.cpp')):
    path = os.path.join(sys.argv[1], source.replace('/', '__')[:-4] + '.gcda')
    ran = counts(path) if os.path.exists(path) else {}; name = None
    for line in open(source):
        m = re.match(r'void (sub_([0-9a-f]{6})(_guest)?)\(win32::WinApplication\* app, x86::CPU& __restrict', line)
        if m: name, address = m[1], m[2]; h = name_hash('_ZN4sc76%d%sEPN5win3214WinApplicationERN3x863CPUE' % (len(name), name)); continue
        if name and re.match(r'\s*// [0-9a-f]{8}  [0-9a-f]+ +f(?!nstsw)', line):
            if ran.get(h) and address not in native and int(address, 16) < 0x49e000: found.append(address)
            name = None
print(len(found), 'functions'); print(' '.join(found))
