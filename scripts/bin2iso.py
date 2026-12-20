# Track 1 of a raw BIN/CUE image -> plain ISO (2048-byte sectors).
import sys, re
binf, cue, out = sys.argv[1:4]
t = open(cue, encoding='latin-1').read()
tr = re.findall(r'TRACK (\d+) (\S+)[\s\S]*?INDEX 01 (\d+):(\d+):(\d+)', t)
print('tracks', tr)
lba = lambda m, s, f: (int(m) * 60 + int(s)) * 75 + int(f)
data = open(binf, 'rb').read(); n = len(data) // 2352
end = lba(*tr[1][2:]) if len(tr) > 1 else n
mode = data[15]; off = 16 if mode == 1 else 24
print('sectors', n, 'data track', end, 'mode', mode, 'remainder', len(data) % 2352)
with open(out, 'wb') as o:
    for i in range(end): o.write(data[i * 2352 + off:i * 2352 + off + 2048])
