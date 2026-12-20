# codemap.py <exe> <out.json>: map functions to original source files, using the __FILE__ strings left in the binary.
# Runs the installed rizin for function discovery; reads the target only.
import json, subprocess, sys, re, collections, bisect, struct
exe, out = sys.argv[1:3]
def rz(cmd):
    r = subprocess.run(['rizin', '-N', '-q', '-e', 'scr.color=0', '-c', cmd, exe], capture_output=True, text=True, timeout=170).stdout
    return r
raw = rz('aaa; echo MARK_F; aflj; echo MARK_S; izj; echo MARK_X; axlj')
p = dict(re.findall(r'MARK_(\w)\s*\n(.*?)(?=\nMARK_|\Z)', raw, re.S))
F = json.loads(p['F']); S = json.loads(p['S']); X = json.loads(p['X'])
json.dump({'functions': F, 'strings': S, 'xrefs': X}, open(out, 'w'))
starts = sorted((f['offset'], f['size'], f['name']) for f in F); keys = [s[0] for s in starts]
def owner(a):
    i = bisect.bisect_right(keys, a) - 1
    return starts[i] if i >= 0 and a < starts[i][0] + max(starts[i][1], 1) + 64 else None
src = {s['vaddr']: s['string'] for s in S if re.search(r'\.(c|cpp|h|cxx)$', s['string'], re.I)}
files = collections.defaultdict(set)
for x in X:
    if x.get('to') in src:
        o = owner(x['from'])
        if o: files[src[x['to']]].add(o[0])
print('functions', len(F), 'total size', sum(f['size'] for f in F), 'source-file strings', len(src), 'functions tagged', len(set().union(*files.values())) if files else 0)
for k in sorted(files, key=lambda k: min(files[k])): print('%08x-%08x %4d  %s' % (min(files[k]), max(files[k]), len(files[k]), k))
for v in sorted(set(src.values()) - set(files)): print('   (no reference found) ', v)
