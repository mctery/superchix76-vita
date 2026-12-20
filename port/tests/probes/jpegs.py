import os, sys, collections
from PIL import Image
root='original/game/data'; used=set()
for f in ('port/tmp/load0.files','port/tmp/menu.out'):
    for l in open(f):
        l=l.strip()
        if l.startswith('data/'): used.add(l[5:].lower())
t=collections.defaultdict(lambda:[0,0,0,0,0,0,0]); kinds=collections.Counter()
for d,_,fs in os.walk(root):
    for f in fs:
        if f.lower().endswith(('.jpg','.jpm')):
            p=os.path.join(d,f); rel=os.path.relpath(p,root).lower(); im=Image.open(p); w,h=im.size
            prog=bool(im.info.get('progressive')); samp=tuple((c[1],c[2]) for c in im.layer) if hasattr(im,'layer') else None
            k='/'.join(rel.split('/')[:-1]); e=t[k]; e[0]+=1; e[1]+=w*h*3; e[2]+=os.path.getsize(p); e[3]+=prog; e[4]+=rel in used; e[5]+=w*h*3*(rel in used)
            kinds[im.mode,prog,samp]+=1
for k in sorted(t): print('%-28s %4d files %6.1f MB decoded %6.1f MB packed, %3d progressive; used in these two loads: %3d files %5.1f MB'%(k,t[k][0],t[k][1]/1e6,t[k][2]/1e6,t[k][3],t[k][4],t[k][5]/1e6))
print('all', sum(e[0] for e in t.values()), 'files %.1f MB decoded'%(sum(e[1] for e in t.values())/1e6))
for k,v in kinds.most_common(): print(v,k)
