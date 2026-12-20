# exports.py <dll>: exported functions of a PE file, "address name".
import sys, struct
d=open(sys.argv[1],'rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; opt=struct.unpack_from('<H',d,pe+20)[0]
base=struct.unpack_from('<I',d,pe+24+28)[0]
def off(rva):
    for i in range(n):
        s=pe+24+opt+40*i; vs,va0,rs,ro=struct.unpack_from('<IIII',d,s+8)
        if va0<=rva<va0+max(vs,rs): return ro+rva-va0
def cstr(o): return d[o:d.index(b'\0',o)].decode('latin-1')
r=struct.unpack_from('<I',d,pe+24+96)[0]
if r:
    _,_,_,_,nm,ob,nf,nn,af,an,ao=struct.unpack_from('<IIHHIIIIIII',d,off(r))
    f=struct.unpack_from('<%dI'%nf,d,off(af))
    names={struct.unpack_from('<H',d,off(ao)+2*i)[0]:cstr(off(struct.unpack_from('<I',d,off(an)+4*i)[0])) for i in range(nn)}
    for i,a in enumerate(f):
        if a: print('%08x %s'%(base+a,names.get(i,'#%d'%(ob+i))))
