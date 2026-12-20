# x86dis.py <exe|dll> <start> <end>: disassemble a virtual address range of a PE file.
import sys, struct
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
d=open(sys.argv[1],'rb').read(); a=int(sys.argv[2],16); b=int(sys.argv[3],16)
pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; opt=struct.unpack_from('<H',d,pe+20)[0]
base=struct.unpack_from('<I',d,pe+24+28)[0]
def off(va):
    for i in range(n):
        s=pe+24+opt+40*i; vs,va0,rs,ro=struct.unpack_from('<IIII',d,s+8)
        if va0<=va-base<va0+max(vs,rs): return ro+(va-base-va0)
for i in Cs(CS_ARCH_X86,CS_MODE_32).disasm(d[off(a):off(a)+(b-a)],a): print('%08x  %-8s %s'%(i.address,i.mnemonic,i.op_str))
