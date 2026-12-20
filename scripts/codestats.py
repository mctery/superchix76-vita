# Recursive-descent survey of a 32-bit PE: function count, instruction mix, indirect jumps, coverage.
import sys, struct, collections, capstone as C, capstone.x86 as X
for path in sys.argv[1:]:
    b = open(path, 'rb').read(); pe = struct.unpack_from('<I', b, 60)[0]; oh = pe + 24
    base, = struct.unpack_from('<I', b, oh + 28); ep, = struct.unpack_from('<I', b, oh + 16); ohs, = struct.unpack_from('<H', b, pe + 20); ns, = struct.unpack_from('<H', b, pe + 6)
    S = [struct.unpack_from('<8sIIII', b, oh + ohs + 40 * i) for i in range(ns)]
    t = next(s for s in S if s[0].startswith(b'.text')); lo = base + t[2]; hi = lo + t[1]; code = b[t[4]:t[4] + t[1]]
    md = C.Cs(C.CS_ARCH_X86, C.CS_MODE_32); md.detail = True
    seen = {}; funcs = {base + ep}; work = [base + ep]; mix = collections.Counter(); ind = collections.Counter()
    for n, vs, va, rs, ro in S:                       # code pointers in data
        if n.startswith(b'.text') or n.startswith(b'.rsrc') or n.startswith(b'.reloc'): continue
        for o in range(0, min(vs, rs) - 3, 4):
            v, = struct.unpack_from('<I', b, ro + o)
            if lo <= v < hi and (code[v - lo - 1] in (0x90, 0xcc, 0xc3) if v > lo else 1): funcs.add(v); work.append(v)
    def run():
        while work:
            a = work.pop()
            while lo <= a < hi and a not in seen:
                i = next(md.disasm(code[a - lo:a - lo + 16], a, 1), None)
                if not i: break
                seen[a] = i.size; m = i.mnemonic; g = i.groups
                mix['x87' if X.X86_GRP_FPU in g or m[0] == 'f' else 'mmx' if X.X86_GRP_MMX in g else 'sse' if X.X86_GRP_SSE1 in g else '3dnow' if X.X86_GRP_3DNOW in g else 'int'] += 1
                if C.CS_GRP_CALL in g or C.CS_GRP_JUMP in g:
                    op = i.operands[0]
                    if op.type == X.X86_OP_IMM:
                        work.append(op.imm)
                        if C.CS_GRP_CALL in g: funcs.add(op.imm)
                    else: ind[('call ' if C.CS_GRP_CALL in g else 'jmp ') + ('table' if op.type == X.X86_OP_MEM and op.mem.scale == 4 and op.mem.index else 'mem' if op.type == X.X86_OP_MEM else 'reg')] += 1
                    if op.type == X.X86_OP_MEM and op.mem.scale == 4 and m == 'jmp' and lo <= op.mem.disp < hi:
                        q = op.mem.disp - lo
                        while q + 4 <= len(code):
                            v, = struct.unpack_from('<I', code, q); q += 4
                            if not lo <= v < hi: break
                            work.append(v)
                if m in ('jmp', 'ret', 'retf', 'int3', 'hlt'): break
                a += i.size
    run()
    p = code.find(b'\x55\x8b\xec')                    # leftover prologues
    while p >= 0:
        if lo + p not in seen: funcs.add(lo + p); work.append(lo + p); run()
        p = code.find(b'\x55\x8b\xec', p + 1)
    print(path.split('/')[-1], 'text', t[1], 'covered %.1f%%' % (100 * sum(seen.values()) / t[1]), 'functions', len([f for f in funcs if f in seen]), 'instructions', len(seen), dict(mix), dict(ind))
