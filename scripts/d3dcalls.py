# d3dcalls.py <did3d.dll>: list COM-style calls with the constants pushed before them, named as IDirect3DDevice3 slots.
import sys, struct, collections, capstone as C
b = open(sys.argv[1], 'rb').read(); base = 0x10000000
pe = struct.unpack_from('<I', b, 60)[0]; n, = struct.unpack_from('<H', b, pe + 6); oh, = struct.unpack_from('<H', b, pe + 20)
t = next(s for s in (struct.unpack_from('<8sIIII', b, pe + 24 + oh + 40 * i) for i in range(n)) if s[0].startswith(b'.text'))
names = {0x24:'BeginScene',0x28:'EndScene',0x30:'SetCurrentViewport',0x40:'Begin',0x48:'Vertex',0x50:'End',0x54:'GetRenderState',0x58:'SetRenderState',0x60:'SetLightState',0x64:'SetTransform',0x70:'DrawPrimitive',0x74:'DrawIndexedPrimitive',0x80:'DrawPrimitiveStrided',0x88:'DrawPrimitiveVB',0x98:'SetTexture',0x9c:'GetTextureStageState',0xa0:'SetTextureStageState',0xa4:'ValidateDevice'}
md = C.Cs(C.CS_ARCH_X86, C.CS_MODE_32); md.skipdata = True; hist = []; out = collections.OrderedDict(); cnt = collections.Counter()
for i in md.disasm(b[t[4]:t[4] + t[3]], base + t[2]):
    hist.append(i)
    if i.mnemonic == 'call' and i.op_str.startswith('dword ptr [e') and '+ 0x' in i.op_str:
        off = int(i.op_str.split('+ ')[1].split(']')[0], 16)
        if off in names and 'esp' not in i.op_str:
            push = []
            for h in reversed(hist[-22:-1]):
                if h.mnemonic in ('call', 'ret', 'jmp'): break
                if h.mnemonic == 'push': push.append(h.op_str)
            cnt[names[off]] += 1; out.setdefault(names[off], []).append('%08x (%s)' % (i.address, ', '.join(push[1:7])))
for k, v in out.items(): print(k, cnt[k]); [print('    ', x) for x in v[:60]]
