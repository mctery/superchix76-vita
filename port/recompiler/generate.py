"""Generates the C++ recompilation of Need for Speed Underground (Speed.exe) into one directory."""

import argparse
import collections
import filecmp
import hashlib
import json
import os
import re
import shutil
import sys
import tempfile
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'disasm'))
import bootstrap
bootstrap.ensure_capstone()
import capstone
import bankcode
from disasm import analysis, codegen, discover, fpustack, image as pe_image, writer

EXE_NAME = 'Speed.exe'
EXE_SHA256 = 'c0fad450912952f53809a54690d235aa8b4e25b9f46650693c7cbee1b4c074b7'
MODULE = 'nfsu'

SETJMP = None
LONGJMP_JUMPS = {}

NO_RETURN = [
    0x6720ea,
    0x6720fb,
    0x670c6c,
]

NATIVE_OVERRIDES = [
    0x672fc8,
    0x674898,
    0x6734a0,
    0x647cb0,
    0x413270,
    0x64abc0,
    0x64b110,
    0x64a694,
    0x64a71f,
    0x64a7f0,
    0x64a8c1,
    0x64aaa5,
    0x4086b0,
    0x4f5730,
    0x514b90,
    0x58e810,
    0x4f3030,
    0x4070a0,
    0x409cd0,
    0x4322a0,
    0x46d1c0,
    0x580240,
    0x478570,
    0x585810,
    0x585410,
    0x588580,
    0x628b30,
    0x6315f0,
    0x425150,
    0x416a10,
    0x4169b0,
    0x410a00,
    0x415120,
    0x4151c0,
    0x5af9e5,
    0x5afb2f,
    0x5ac69c,
    0x5abdaf,
    0x5ac443,
    0x5ac8e5,
    0x654050,
    0x64e330,
    0x64e2f0,
    0x655880,
    0x64bbd0,
    0x656d70,
    0x65a880,
    0x65a9a0,
    0x661f60,
    0x65fad0,
    0x65b3f0,
    0x446620,
    0x40db20,
    0x440a40,
    0x4400e0,
    0x4407b0,
    0x564b10,
    0x564bb0,
    0x564bd0,
    0x564cd0,
    0x564db0,
    0x4387e0,
    0x583ea0,
    0x583f20,
    0x567370,
    0x5416e0,
    0x567450,
    0x567310,
    0x540830,
    0x5677d0,
    0x567740,
    0x567710,
    0x458750,
    0x4733a0,
    0x5a5c30,
    0x446730,
    0x40a580,
    0x542e40,
    0x542c20,
    0x542400,
    0x58d190,
    0x407db0,
    0x5a8a50,
    0x5a8640,
    0x544f30,
    0x5447c0,
    0x5443f0,
    0x410400,
    0x410550,
    0x410650,
    0x410700,
    0x40ed10,
    0x40e6d0,
    0x4102f0,
    0x40f3d0,
    0x40f7c0,
    0x4100a0,
    0x40fae0,
    0x40e740,
    0x40e7b0,
    0x40e900,
    0x40eb30,
    0x40eb60,
    0x53f540,
    0x53f500,
    0x408f00,
    0x409180,
    0x408b20,
    0x4090a0,
    0x40cd40,
    0x40d090,
    0x40d370,
    0x40d6e0,
    0x409b70,
    0x420b40,
    0x420310,
    0x4774a0,
    0x474a90,
    0x420380,
    0x420890,
    0x44b1b0,
    0x462430,
    0x48e8b0,
    0x51d240,
    0x445050,
    0x4483c0,
    0x409580,
    0x571050,
    0x58a240,
    0x592100,
    0x570db0,
    0x570950,
    0x4ae650,
    0x570d00,
    0x56dc30,
    0x40f0f0,
    0x56cf10,
    0x56d0c0,
    0x56d700,
    0x569460,
    0x5437f0,
    0x544390,
    0x591e40,
    0x5791c0,
    0x577010,
    0x57a530,
    0x42a790,
    0x426450,
    0x429620,
    0x4267a0,
    0x426930,
    0x595670,
    0x4281e0,
    0x4286a0,
    0x589f00,
    0x58e040,
    0x430730,
    0x5793e0,
    0x435570,
    0x469580,
    0x468060,
    0x46b5e0,
    0x471de0,
    0x46ea50,
    0x472f30,
    0x473a90,
    0x468fe0,
    0x472830,
    0x46bae0,
    0x404110,
    0x403a60,
    0x40c910,
    0x40f1e0,
    0x40ed50,
    0x40c300,
    0x570c70,
    0x4ae7d0,
    0x56d8d0,
]

PATCHES = [
    (0x40ddcf, '8b4558 db4018 c74424200000803f da7014 8b4504 83f801 740f 83f804 740a 83f802 7405 83f805 7518'
               ' d905747c6b00 8b0d707c6b00 d8356c7c6b00 894c2420 dec9 83f808 7405 83f809 7508 ddd8 d905f0cc6c00',
               '8b4504 b936000000 0fa3c1 721f d9e8 d9542420 2c08 3c01 760b 8b4d58 db4118 da7114 eb2e'
               ' d905f0cc6c00 eb26 db0538107000 da3534107000 d90508ca6c00 dcf9 d905747c6b00 d9542420'
               ' d8356c7c6b00 dec9'),
    (0x40de59, 'd8e9', 'd8ea'),
    (0x40de65, 'd8f9', 'd8fa'),
    (0x40de9b, 'ddd8', 'ddd9'),
    (0x40debb, 'd83dbcc76c00 d91f', 'd8f9 d91f ddd8 9090'),
    (0x40dcdb, 'a134107000 d1f8 89442400 da7c2400', 'd80d0ccc6c00 da3d38107000 909090'),
    (0x42f09e, 'db0538107000 d8ca da3534107000', 'd90508ca6c00 d8ca 909090909090'),
    (0x40bf07, 'd80d14c96c00', 'd80d40346d00'),
    (0x40bf15, 'd825bcc76c00', 'd82544346d00'),
    (0x40bf98, 'd80d14c96c00', 'd80d40346d00'),
    (0x40bf9e, 'd825bcc76c00', 'd82544346d00'),
    (0x40bffd, 'd80d14c96c00', 'd80d40346d00'),
    (0x40c009, 'd825bcc76c00', 'd82544346d00'),
    (0x40c051, 'd80d14c96c00', 'd80d40346d00'),
    (0x40c062, 'd825bcc76c00', 'd82544346d00'),
    (0x409274, 'c74424200000803f c744242400000000', '8b0d44346d00 894c2420 8364242400 90'),
    (0x40af38, 'f7348dac2a7000', 'f7348d00386d00'),
    (0x40af64, '8d04c5c02a7000', '8d04c510386d00'),
    (0x4098a2, '833d5c64730001', '833d003a6d0001'),
    (0x410c3e, '893564107000 893568107000 5e c3 90909090', 'c70564107000 02000000 893568107000 5e c3'),
    (0x40b403, '7526', 'eb26'),
]

MUTABLE_CONSTANTS = [(0x6d3440, 8), (0x6d3800, 0x200), (0x6d3a00, 4)]

THREAD_SEGMENTS = []

FPU_DELTAS = {}

FLAGS_PRESERVED = []

NOT_INDIRECT = [
    0x4e4f4e,
]

JUMP_TARGETS = {
    0x67a465: [0x67be80, 0x67a4fc, 0x67a512, 0x67bef4, 0x67daf1, 0x67a50d, 0x67dc31],
    0x67a4f1: [0x673824, 0x67a5a6, 0x67a53f, 0x67a504, 0x67a53d, 0x67a567],
}

SIMD_GATED = [
    (0x5b0000, 0x620000, 'D3DX: PSGP tables 0x6d4ac0, MMX blitter probe'),
    (0x624000, 0x627000, 'EA render command kernels (SSE/3DNow! opcodes chosen at 0x6212a0)'),
    (0x63f000, 0x649000, 'EA memcpy/memset dispatchers, EA MMX helpers, movie MMX kernels'),
    (0x64f000, 0x663000, 'audio library mixers (flags 0x713eeb, 0x7172f4)'),
    (0x673000, 0x680000, 'CRT libm SSE2 paths (0x792fb8)'),
    (0x682f00, 0x683100, 'D3DX MMX blitter (0x6ecd04)'),
]

GENERATED_FILE = re.compile(r'^%s(\.[0-9a-f]+)?\.(cpp|h)$|^%s_layout\.h$|^%s_bank\.cpp$' % (MODULE, MODULE, MODULE))


class GameModule:
    def __init__(self, image, subroutines):
        self.application_name = MODULE
        self.image = image
        self.entry_point = image.entry_point
        self.exported_symbols = []
        self.subroutines = subroutines


def check_binary(directory):
    path = os.path.join(directory, EXE_NAME)
    if not os.path.isfile(path):
        sys.exit('missing %s' % path)
    with open(path, 'rb') as f:
        sha256 = hashlib.sha256(f.read()).hexdigest()
    if sha256 != EXE_SHA256:
        sys.exit('%s: SHA-256 %s, expected %s' % (path, sha256, EXE_SHA256))
    return pe_image.Image(path)


def apply_patches(image):
    for address, original, patched in PATCHES:
        original, patched = bytes.fromhex(original), bytes.fromhex(patched)
        s = image.section_of(address)
        if s is None or len(original) != len(patched):
            sys.exit('patch 0x%x: no section or lengths differ' % address)
        offset = address - s.address
        if s.data[offset:offset + len(original)] != original:
            sys.exit('patch 0x%x: bytes %s, expected %s'
                     % (address, s.data[offset:offset + len(original)].hex(), original.hex()))
        s.data = s.data[:offset] + patched + s.data[offset + len(patched):]


def simd_range(address):
    return next((r for r in SIMD_GATED if r[0] <= address < r[1]), None)


def write_analysis(path, program, module, discovery):
    functions = []
    for sub in module.subroutines:
        a = sub.get_entry_point()
        info = program.stack.get(a)
        functions.append({'entry': a, 'origin': discovery.origin[a], 'ret_live': program.ret_live[a],
                          'live_in': program.live_in[a], 'preserved': info.preserved if info else 0,
                          'native': a in program.native_overrides, 'instructions': len(sub.instructions),
                          'no_return': a in discovery.no_return, 'address_taken': a in program.address_taken})
    sections = [{'name': s.name, 'address': s.address, 'length': s.virtual_size} for s in module.image.sections]
    tables = [{'address': t.address, 'targets': t.targets, 'bounded': t.bounded} for t in discovery.tables.values()]
    rejected = [{'address': a, 'origin': o, 'reason': r} for a, (o, r) in sorted(discovery.rejected.items())]
    sources = {'code_refs': {a: sorted(s) for a, s in discovery.code_refs.items()},
               'data_pointers': {a: sorted(s) for a, s in discovery.data_pointers.items()},
               'string_pointers': {a: sorted(s) for a, s in discovery.string_pointers.items()}}
    traps = [{'address': a, 'mnemonic': m, 'class': k} for a, m, k in sorted(set(codegen.simd_sites))]
    code_ranges = []
    for a in sorted(discovery.code):
        end = a + discovery.decoded[a].size
        if code_ranges and a <= code_ranges[-1][1]:
            code_ranges[-1][1] = max(code_ranges[-1][1], end)
        else:
            code_ranges.append([a, end])
    mnemonics = collections.Counter(discovery.decoded[a].mnemonic for a in discovery.code)
    with open(path, 'w') as f:
        json.dump({'functions': functions, 'sections': sections, 'tables': tables, 'gaps': discovery.gaps(),
                   'rejected': rejected, 'sources': sources, 'simd_traps': traps,
                   'unsupported': sorted(set(codegen.unhandled_sites)), 'rounds': discovery.rounds,
                   'index_tables': discovery.index_tables, 'code_ranges': code_ranges,
                   'mnemonics': dict(mnemonics), 'no_return': sorted(discovery.no_return)}, f)


def sync_output(stage, out_dir):
    names = set(os.listdir(stage))
    changed = removed = 0
    for name in sorted(names):
        assert GENERATED_FILE.match(name), name
        target = os.path.join(out_dir, name)
        if not os.path.isfile(target) or not filecmp.cmp(os.path.join(stage, name), target, shallow=False):
            shutil.copyfile(os.path.join(stage, name), target)
            changed += 1
    for name in os.listdir(out_dir):
        if name not in names and GENERATED_FILE.match(name) and os.path.isfile(os.path.join(out_dir, name)):
            os.remove(os.path.join(out_dir, name))
            removed += 1
    print('generated %d files into %s (%d changed, %d removed)' % (len(names), out_dir, changed, removed))


def report(discovery, module, program):
    image = module.image
    origins = collections.Counter(discovery.origin[s.get_entry_point()] for s in module.subroutines)
    instructions = sum(len(s.instructions) for s in module.subroutines)
    code_bytes = sum(discovery.decoded[a].size for a in discovery.code)
    text = sum(s.virtual_size for s in image.code_sections)
    print('functions: %d (%s); %d no-return, %d address-taken; %d discovery rounds'
          % (len(module.subroutines), ', '.join('%s %d' % kv for kv in sorted(origins.items())),
             len(discovery.no_return), len(program.address_taken), discovery.rounds))
    print('instructions: %d emitted, %d distinct (%d of %d code-section bytes)'
          % (instructions, len(discovery.code), code_bytes, text))
    print('jump tables: %d (%d bounded by their switch), byte index tables: %d'
          % (len(discovery.tables), sum(t.bounded for t in discovery.tables.values()), len(discovery.index_tables)))
    reasons = collections.Counter(discovery.rejected.values())
    print('pointer candidates rejected: %d (%s); text dwords skipped: %d'
          % (len(discovery.rejected), ', '.join('%s/%s %d' % (o, r, n) for (o, r), n in sorted(reasons.items())),
             len(discovery.string_pointers)))
    gaps = discovery.gaps()
    print('code-section bytes outside functions and tables (not padding): %d in %d ranges'
          % (sum(b - a for a, b in gaps), len(gaps)))
    mnemonics = collections.Counter(discovery.decoded[a].mnemonic for a in discovery.code)
    print('mnemonics: %d distinct' % len(mnemonics))
    calls = fpustack.audit(program)
    print('indirect calls: %d; import table %d (host, no check); float result inferred %d, none inferred %d '
          '(checked: %s); open %d and no static x87 depth %d (stack in cpu.fpu, no check)'
          % (sum(calls.values()), calls.get(('import', 0), 0), calls.get(('inferred', 1), 0),
             calls.get(('inferred', 0), 0), 'yes' if program.indirect_fpu_checked else 'no',
             sum(n for (k, _), n in calls.items() if k == 'open'),
             sum(n for (k, _), n in calls.items() if k == 'unknown')))
    problems = 0
    if program.abi_flags:
        flags = analysis.C.ALL_FLAGS
        readers = sorted(a for a, m in program.live_in.items() if m & flags)
        producers = sorted(a for a, m in program.ret_live.items() if m & flags)
        contract = program.flag_contract()
        print('flag convention: %d functions read flags at entry, %d return flags; indirect jumps with flags: %d '
              '(%d functions write them back)' % (len(readers), len(producers), len(contract['indirect_tails']),
                                                  len(program.indirect_returners)))
        for kind, sites in contract.items():
            if kind == 'indirect_tails':
                continue
            for a, m in sites:
                print('FLAG CONVENTION BROKEN (%s): 0x%x %s' % (kind, a, analysis.state_names(m)))
                problems += 1
    traps = collections.defaultdict(set)
    for fn in program.functions.values():
        for i in fn.reachable:
            ins = fn.instructions[i]
            if fn.effects[i].boundary == 'trap':
                traps[getattr(ins, 'reason', None) or ins.mnemonic].add(ins.address)
    simd = set(a for a, _, _ in codegen.simd_sites)
    for name, sites in sorted(traps.items()):
        if sites & simd:
            continue
        sites = sorted(sites)
        print('trap: %-28s %4d site(s): %s' % (name, len(sites), ' '.join('0x%x' % a for a in sites[:12])))
    by_range = collections.Counter()
    for a, m, kind in sorted(set(codegen.simd_sites)):
        r = simd_range(a)
        if r is None:
            print('UNGATED SIMD instruction: 0x%x %s (%s)' % (a, m, kind))
            problems += 1
        else:
            by_range[(r[2], kind)] += 1
    for (where, kind), n in sorted(by_range.items()):
        print('gated SIMD trap: %-6s %5d in %s' % (kind, n, where))
    if codegen.unhandled_sites:
        unhandled = collections.Counter(m for _, m in set(codegen.unhandled_sites))
        print('UNSUPPORTED instructions (trap at run time): %s' % ', '.join('%s x%d' % kv for kv in unhandled.items()))
        problems += len(set(codegen.unhandled_sites))
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--binaries', required=True, help='directory with %s' % EXE_NAME)
    parser.add_argument('--out', required=True, help='output directory for the generated sources')
    parser.add_argument('--analysis', help='also write the analysis summary (JSON) for test tools')
    parser.add_argument('--memory-x87', action='store_true',
                        help='keep the x87 stack in cpu.fpu instead of C++ locals (for comparisons)')
    parser.add_argument('--memory-registers', action='store_true',
                        help='keep x86 registers in cpu instead of C++ locals (for comparisons)')
    parser.add_argument('--flags-across-calls', action='store_true',
                        help='pass flags through calls and returns as any code may read them (for comparisons)')
    parser.add_argument('--partial-reads', action='store_true',
                        help='count partial register writes as reads of the whole register (for comparisons)')
    parser.add_argument('--load-constants', action='store_true',
                        help='x87 operands of read-only data loaded from memory, not folded (for comparisons)')
    parser.add_argument('--preempt-call', action='store_true',
                        help='loop preemption points call the yield directly, not through the stub (for comparisons)')
    parser.add_argument('--alias-cpu', action='store_true',
                        help='no restrict on the cpu parameter of translated functions (for comparisons)')
    parser.add_argument('--flag-audit', action='store_true',
                        help='check at run time that every flag read from cpu was stored there (logs the reader)')
    parser.add_argument('--fpu-check', action='store_true',
                        help='assert the x87 depth after every call whose depth is known (finds leaking callees)')
    args = parser.parse_args()
    started = time.time()
    image = check_binary(args.binaries)
    apply_patches(image)
    print('%s: SHA-256 ok, %d sections, %d relocations, %d imports, %d patches'
          % (EXE_NAME, len(image.sections), len(image.relocations), len(image.imports), len(PATCHES)))
    os.makedirs(args.out, exist_ok=True)

    cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    cs.detail = True
    discovery = discover.Discovery(image, cs, no_return=NO_RETURN)
    discovery.discover(extra_entries=NATIVE_OVERRIDES + ([SETJMP] if SETJMP is not None else []))
    print('discovery took %.0f s' % (time.time() - started))
    subroutines = [discovery.subroutine(e) for e in sorted(discovery.entries)]
    module = GameModule(image, subroutines)
    mutable = MUTABLE_CONSTANTS + [(a, len(bytes.fromhex(o))) for a, o, _ in PATCHES]
    program = analysis.Program([module], THREAD_SEGMENTS, [], {}, FLAGS_PRESERVED, NOT_INDIRECT, NATIVE_OVERRIDES,
                               local_registers=not args.memory_registers, local_x87=not args.memory_x87,
                               setjmp=SETJMP, longjmp_jumps=LONGJMP_JUMPS, fpu_check=args.fpu_check,
                               fpu_deltas=FPU_DELTAS, preempt_loops=True,
                               address_taken=discovery.address_taken, abi_flags=not args.flags_across_calls,
                               jump_targets=JUMP_TARGETS, flag_audit=args.flag_audit, partial_reads=args.partial_reads,
                               fold_constants=not args.load_constants, mutable_constants=mutable,
                               restrict_cpu=not args.alias_cpu, preempt_stub=not args.preempt_call)
    program.analyze()
    missing = sorted(set(x.target for fn in program.functions.values() for i in fn.reachable for x in fn.exits[i]
                         if x.kind in ('call', 'tail') and x.target not in program.functions))
    if missing:
        sys.exit('calls to addresses that are no function: %s' % ' '.join('0x%x' % a for a in missing[:20]))
    with tempfile.TemporaryDirectory(prefix='nfsugen-') as stage:
        writer.Writer(module, program, stage).write()
        bankcode.write(args.binaries, image, capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32), stage)
        sync_output(stage, args.out)
    if args.analysis:
        write_analysis(args.analysis, program, module, discovery)
    problems = report(discovery, module, program)
    print('generation took %.0f s' % (time.time() - started))
    if problems:
        sys.exit('%d unsupported or ungated instruction(s) or flag convention break(s) in reachable code' % problems)


if __name__ == '__main__':
    main()
