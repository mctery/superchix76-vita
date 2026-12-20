# drvtable.py <exe>: recover the renderer function-table layout from the loader at 0x468900 (name pushed, result stored one step later).
import sys, struct, capstone as C
b = open(sys.argv[1], 'rb').read(); base = 0x400000
md = C.Cs(C.CS_ARCH_X86, C.CS_MODE_32); prev = cur = None; rows = []
s = lambda a: b[a - base:b.index(b'\0', a - base)].decode()
for i in md.disasm(b[0x68900:0x68a90], 0x468900):
    if i.mnemonic == 'push' and i.op_str.startswith('0x4c4'): prev, cur = cur, s(int(i.op_str, 16))
    elif i.mnemonic == 'mov' and i.op_str.startswith('dword ptr [esi + ') and i.op_str.endswith('eax'):
        rows.append((int(i.op_str.split('+ ')[1].split(']')[0], 16), prev if len(rows) < 31 else cur))
    elif i.mnemonic == 'ret': break
for o, n in sorted(rows): print('+0x%02x  %s' % (o, n))
