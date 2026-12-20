import os, hashlib, sys
from PIL import Image, features
import numpy as np
print('Pillow with libjpeg-turbo', features.check_feature('libjpeg_turbo'), features.version_feature('libjpeg_turbo'))
for name, files in (('load0','port/tmp/load0.files'),('menu','port/tmp/menu.out')):
    got=dict(l.split() for l in open('port/tmp/%s.pixels'%name)); seen={}; n=0
    for l in open(files):
        l=l.strip()
        if l.startswith('data/') and l.lower().endswith(('.jpg','.jpm')):
            im=Image.open('emu2/portable/fs/ux0/data/SuperChix76/'+l); n+=1
            p=np.asarray(im.convert('RGB') if im.mode=='L' else im)
            for k,v in (('top down',p),('bottom up',p[::-1]),('mirrored',p[:,::-1])): seen[hashlib.md5(v.tobytes()).hexdigest()]=(l,k)
    hit=[seen[h] for h in got if h in seen]; miss=[(h,got[h]) for h in got if h not in seen]
    import collections
    print(name, 'JPEG files read', n, 'pictures in the game', len(got), 'identical to libjpeg-turbo', len(hit), collections.Counter(k for l,k in hit), 'others', miss[:12])
