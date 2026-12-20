# fn.py <file.c> <address> [...]: print those decompiled functions.
import sys,re
s=open(sys.argv[1]).read(); parts=re.split(r'(?m)^// ==== ',s)[1:]
idx={p.split(' ',1)[0]:p for p in parts}
for a in sys.argv[2:]:
    k=a.lower().replace('0x','').zfill(8); p=idx.get(k) or next((v for v in parts if v.split('\n')[0].split(' ')[1]==a),None)
    print('// '+(p or a+' not found').rstrip()+'\n')
