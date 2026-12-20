# pe.py: small helpers to read a PE file by virtual address (import it, or: pe.py <file> <address> <dwords>).
import struct, sys
class PE:
    def __init__(s, path):
        s.d=d=open(path,'rb').read(); pe=struct.unpack_from('<I',d,0x3c)[0]; s.n=struct.unpack_from('<H',d,pe+6)[0]
        s.opt=pe+24; s.tab=s.opt+struct.unpack_from('<H',d,pe+20)[0]; s.base=struct.unpack_from('<I',d,s.opt+28)[0]
        s.sec=[struct.unpack_from('<IIII',d,s.tab+40*i+8) for i in range(s.n)]
    def off(s, va):
        for vs,va0,rs,ro in s.sec:
            if va0<=va-s.base<va0+rs: return ro+va-s.base-va0
    def dw(s, va):
        o=s.off(va); return struct.unpack_from('<I',s.d,o)[0] if o is not None else 0
    def cs(s, va, limit=120):
        o=s.off(va)
        if o is None: return None
        t=s.d[o:s.d.find(b'\0',o)]
        return t.decode('latin-1') if 0<len(t)<limit and all(32<=c<255 for c in t) else None
    def find(s, value):
        b=struct.pack('<I',value); i=-1
        while (i:=s.d.find(b,i+1))>=0:
            for vs,va0,rs,ro in s.sec:
                if ro<=i<ro+rs: yield s.base+va0+i-ro
if __name__=='__main__':
    p=PE(sys.argv[1]); a=int(sys.argv[2],16)
    for i in range(int(sys.argv[3])): v=p.dw(a+4*i); print('%08x: %08x %s'%(a+4*i,v,p.cs(v) or ''))
