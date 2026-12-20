# replay.py <snap.bin> <elf> [--stop <function>] [--top n] [--blocks file]: runs the main thread of the port from a snapshot
# (src/port/snapshot.cpp) in Unicorn until the named function and counts the ARM instructions by function. With a simple model
# of the Cortex-A9 (below) it estimates the processor time of one picture on the Vita.
import argparse, bisect, collections, struct, subprocess, sys, time
from unicorn import *
from unicorn.arm_const import *
from capstone import *
from capstone.arm import *
P = argparse.ArgumentParser(); P.add_argument('snap'); P.add_argument('elf'); P.add_argument('--stop', default='submitFrame'); P.add_argument('--top', type=int, default=45)
P.add_argument('--limit', type=int, default=120); P.add_argument('--function', default='', help='print the hottest blocks of this function')
P.add_argument('--callers', default='', help='who calls these functions, comma separated')
P.add_argument('--translated', action='store_true', help='run the translated functions instead of the native ones (translated=1 in sc76.cfg)')
P.add_argument('--alignment', action='store_true', help='report the accesses that the processor of the Vita does not allow: vldr, ldrd, ldm ... at addresses that are no multiple of four'); A = P.parse_args()
f = open(A.snap, 'rb'); H = struct.unpack('<30I', f.read(120)); regs, thread, marker = H[:28], H[28], H[29]
chunks = []
while True:
    b = f.read(8)
    if len(b) < 8: break
    a, n = struct.unpack('<II', b); chunks.append((a, f.read(n)))
nm = subprocess.run(['../tools/vitasdk/bin/arm-vita-eabi-nm', '-n', A.elf], capture_output=True, text=True).stdout
sym = [(int(l.split()[0], 16), l.split()[2], l.split()[1]) for l in nm.splitlines() if len(l.split()) == 3]
name2 = {n: a for a, n, t in sym}; slide = (marker & ~1) - (next(a for n, a in name2.items() if n.startswith('_ZN4port8snapshotE')) & ~1)
code = sorted((a & ~1, n) for a, n, t in sym if t in 'tTwW' and not n.startswith('$')); starts = [a for a, n in code]
def where(pc):
    i = bisect.bisect_right(starts, pc - slide) - 1
    return code[i][1] if i >= 0 else '?'
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB); uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A9)
mapped = set()
def need(a, n):
    for p in range(a >> 16, (a + n - 1 >> 16) + 1):
        if p not in mapped: uc.mem_map(p << 16, 0x10000); mapped.add(p)
for a, d in chunks: need(a, len(d)); uc.mem_write(a, d)
uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | 0xf << 20); uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
for i in range(8): uc.reg_write(UC_ARM_REG_R4 + i, regs[i])
uc.reg_write(UC_ARM_REG_SP, regs[8]); uc.reg_write(UC_ARM_REG_LR, regs[9]); uc.reg_write(UC_ARM_REG_R0, 1)
for i in range(8): uc.reg_write(UC_ARM_REG_D8 + i, regs[10 + 2 * i] | regs[11 + 2 * i] << 32)
uc.reg_write(UC_ARM_REG_FPSCR, regs[26] & 0x03ffffff); uc.reg_write(UC_ARM_REG_C13_C0_3, regs[27])
stubs = {a & ~1: n for a, n, t in sym if n.startswith('sce')}
calls = collections.Counter(); clock = [5000000]
def svc(uc, number, data):
    pc = uc.reg_read(UC_ARM_REG_PC); n = None
    for back in (0, 4, 8):
        if pc - back - slide in stubs: n = stubs[pc - back - slide]; break
    calls[n] += 1; r0 = 0
    if n == 'sceKernelGetThreadId': r0 = thread
    elif n and n.startswith('sceKernelGetProcessTime'):
        clock[0] += 20; r0 = clock[0] & 0xffffffff; uc.reg_write(UC_ARM_REG_R1, 0)
    uc.reg_write(UC_ARM_REG_R0, r0)
uc.hook_add(UC_HOOK_INTR, svc)
faults = collections.Counter()
def missing(uc, access, address, size, value, data):
    faults[address >> 20] += 1; need(address, size); return True
uc.hook_add(UC_HOOK_MEM_UNMAPPED, missing)
count = collections.Counter(); size_of = {}
edges = collections.Counter(); watch = {a + slide for a, n in code if any(c and c in n for c in A.callers.split(','))}
def block(uc, address, size, data):
    count[address] += 1; size_of[address] = size
    if address in watch: edges[uc.reg_read(UC_ARM_REG_LR) & ~1, address] += 1
WAITERS = 40                    # m_preemptWaiters in WinApplication: nobody waits for the lock, as in nearly every picture
def quiet(uc, address, size, data): uc.mem_write(uc.reg_read(UC_ARM_REG_R0) + WAITERS, bytes(4)); uc.hook_del(first[0])
first = [uc.hook_add(UC_HOOK_CODE, quiet, begin=next(a for a, n in code if '12yieldContext' in n) + slide, end=next(a for a, n in code if '12yieldContext' in n) + slide)]
uc.hook_add(UC_HOOK_BLOCK, block)
strict = {}; bad = collections.Counter(); checked = [0]          # places in the native functions with accesses that have to be aligned
def place(uc, address, size, data):
    e = strict.get(address)
    if e:
        checked[0] += 1
        if uc.reg_read(e[0]) % e[1]: bad[address] += 1
if A.alignment:
    reader = Cs(CS_ARCH_ARM, CS_MODE_THUMB); reader.detail = True; reader.skipdata = True
    for i, (a, n) in enumerate(code):
        if not any(w in n for w in ('6native', '5did3d', '4port')): continue
        last = code[i + 1][0]
        for ins in reader.disasm(bytes(uc.mem_read(a + slide, last - a)), a + slide):
            m = ins.mnemonic; memory = [o for o in ins.operands if o.type == ARM_OP_MEM] if ins.id else []
            many = m.startswith(('vldm', 'vstm', 'ldm', 'stm')); w = ins.op_str.split(':')
            n4 = int(w[1].split(']')[0].split(',')[0], 0) // 8 if len(w) > 1 else 4 if many or m.startswith(('vldr', 'vstr', 'ldrd', 'strd', 'ldrex', 'strex')) else 0
            base = ins.operands[0].reg if many else memory[0].mem.base if memory else 0
            if n4 and base and base != ARM_REG_PC: strict[ins.address] = (getattr(sys.modules[__name__], 'UC_ARM_REG_' + ins.reg_name(base).upper().replace('SB', 'R9').replace('SL', 'R10').replace('FP', 'R11').replace('IP', 'R12')), n4)
        uc.hook_add(UC_HOOK_CODE, place, begin=a + slide, end=last + slide - 1)
if A.translated:                    # the data lies elsewhere than in the file: its place is what the first lines of a native function's entry load
    entry = next(a for a, n in code if n.startswith('_ZN4sc7610sub_460470E')); reader = Cs(CS_ARCH_ARM, CS_MODE_THUMB); low = {}; flag = name2['_ZN2rc12g_translatedE']
    for ins in reader.disasm(bytes(uc.mem_read(entry + slide, 48)), entry + slide):
        w = ins.op_str.replace('#', '').split(', ')
        if ins.mnemonic == 'movw': low[w[0]] = int(w[1], 0)
        if ins.mnemonic == 'movt' and (low.get(w[0], 1) - flag) % 0x1000 == 0: uc.mem_write(int(w[1], 0) << 16 | low[w[0]], b'\1'); print('runs the translated functions'); break
stops = [a for a, n in code if A.stop in n]; assert stops, 'no such function'
for a in stops: uc.hook_add(UC_HOOK_CODE, lambda uc, address, size, data: (print('reached', where(address)), uc.emu_stop()), begin=a + slide, end=a + slide)
t = time.time()
try: uc.emu_start(regs[9] | 1, 0xfffffff0, timeout=A.limit * 1000000)
except UcError as e: print('stopped:', e, 'at', hex(uc.reg_read(UC_ARM_REG_PC)), where(uc.reg_read(UC_ARM_REG_PC)))
print('ran %.1f s' % (time.time() - t), 'ended in', where(uc.reg_read(UC_ARM_REG_PC))); print('system calls', dict(calls.most_common(20))); print('memory outside the snapshot', {hex(k << 20): v for k, v in faults.items()})

if A.alignment:
    print('%d accesses that have to be aligned, %d such places in the native functions; wrong: %d' % (checked[0], len(strict), sum(bad.values())))
    for pc, n in bad.most_common(20):
        ins = next(reader.disasm(bytes(uc.mem_read(pc, 4)), pc)); print('%7d times %x in %s: %s %s' % (n, pc - slide, where(pc), ins.mnemonic, ins.op_str))

# ---- The cost of a block on a Cortex-A9: two instructions a cycle, one of them a load or store, one floating-point instruction
# a cycle, results after the latencies of ARM's manual. Caches are taken as warm (add a share for misses).
md = Cs(CS_ARCH_ARM, CS_MODE_THUMB); md.detail = True
def cost(ins):
    m = ins.mnemonic; d = m.endswith('f64'); q = any(ins.reg_name(o.reg).startswith('q') for o in ins.operands if o.type == ARM_OP_REG)
    if m.startswith(('vldm', 'vstm', 'vpush', 'vpop')): return 'fl', 1 + (len(ins.operands) + 1) // 2, 3
    if m.startswith(('vldr', 'vstr')): return 'fl', 1, 2
    if m.startswith(('vld', 'vst')): return 'fl', 2 if q else 1, 4
    if m.startswith('vdiv'): return 'f', 20 if d else 10, 25 if d else 15
    if m.startswith('vsqrt'): return 'f', 27 if d else 13, 32 if d else 17
    if m.startswith(('vmla', 'vmls', 'vnmla', 'vnmls')): return 'f', 2 if d or q else 1, 9 if d or q else 8
    if m.startswith(('vmul', 'vnmul')): return 'f', 2 if d or q else 1, 6 if d or q else 5
    if m.startswith(('vadd', 'vsub', 'vcvt', 'vcmp', 'vrec', 'vrsq', 'vmin', 'vmax')): return 'f', 2 if q else 1, 4
    if m.startswith('vmrs'): return 'fx', 1, 5                  # waits for the comparison
    if m.startswith('vmov') and any(o.type == ARM_OP_REG and ins.reg_name(o.reg).startswith('r') for o in ins.operands): return 'fx', 1, 5
    if m.startswith('v'): return 'f', 1, 2
    if m.startswith(('ldm', 'stm', 'push', 'pop')): return 'l', max(1, len(ins.operands) // 2), 2
    if m.startswith(('ldr', 'str', 'ldrd', 'strd')): return 'l', 1, 3
    if m.startswith(('mul', 'mla', 'smull', 'umull', 'umla', 'smla')): return 'i', 2, 4
    return 'i', 0, 1
def simulate(address, size):
    data = bytes(uc.mem_read(address, size)); ready = {}; t = 0.0; fp = ls = 0.0; n = 0; last = 0.0
    for ins in md.disasm(data, address):
        n += 1; kind, issue, latency = cost(ins); read, write = ins.regs_access()
        start = max([t] + [ready.get(r, 0) for r in read])
        if kind in ('f', 'fl', 'fx'): start = max(start, fp); fp = start + max(1, issue)
        if kind in ('l', 'fl'): start = max(start, ls); ls = start + max(1, issue)
        for r in write: ready[r] = start + latency
        t += 0.5; last = max(last, start + (latency if kind == 'fx' else 1))
        # out of order: the issue point moves on, but not farther than a window of about 20 instructions ahead
        t = max(t, start - 10)
    return n, max(t, last)
total = collections.Counter(); cycles = collections.Counter(); entered = collections.Counter(); hot = []
for a, c in count.items():
    n, cy = simulate(a, size_of[a]); w = where(a); total[w] += n * c; cycles[w] += (cy + 1) * c
    if a - slide in starts: entered[w] += c
    hot.append(((cy + 1) * c, c, n, cy, a, w))
T, C = sum(total.values()), sum(cycles.values()); print('instructions %.2f million, about %.2f million cycles: %.1f ms at 444 MHz, with warm caches' % (T / 1e6, C / 1e6, C / 444e3))
import re
short = lambda w: re.sub(r'^_ZN\d+sc76.*?11Application\d+(.*?)ERN.*$', r'\1', w)[:60]
for w, c in cycles.most_common(A.top): print('%5.1f%% %8.0f cycles %8d instructions %7d calls  %s' % (100 * c / C, c, total[w], entered[w], short(w)))
by = collections.Counter()
for (frm, to), c in edges.items(): by[short(where(to)), short(where(frm))] += c
for (to, frm), c in sorted(by.items(), key=lambda e: (e[0][0], -e[1])): print('%-24s called %6d times by %s' % (to, c, frm))
if A.function:
    for c, k, n, cy, a, w in sorted((h for h in hot if A.function in h[5]), reverse=True)[:12]:
        print('--- %d times, %d instructions, %.0f cycles' % (k, n, cy))
        for ins in md.disasm(bytes(uc.mem_read(a, size_of[a])), a): print('   %x %s %s' % (ins.address - slide, ins.mnemonic, ins.op_str))
