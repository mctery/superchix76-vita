# The cost of a block of Thumb-2 code on a Cortex-A9, for replay.py and loadtime.py: two instructions a cycle, one of them a load
# or store, one floating-point instruction a cycle, results after the latencies of ARM's manual. Caches are taken as warm.
from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB
from capstone.arm import ARM_OP_REG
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


def simulate(data, address):
    """Instructions and cycles of one run of the block."""
    ready = {}; t = 0.0; fp = ls = 0.0; n = 0; last = 0.0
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
