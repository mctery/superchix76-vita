import bisect

from capstone import x86 as X

from .subroutine import FakeJmpInstruction, FakeTrapInstruction, Subroutine

JCC_PREFIX = 'j'
LOOPS = ('loop', 'loope', 'loopne', 'jecxz', 'jcxz')
STOPS = ('ret', 'retf', 'jmp', 'int3', 'hlt', 'ud2', 'iretd', 'ljmp')
PADDING = (0xcc, 0x90)
IMPLAUSIBLE = {'in', 'out', 'insb', 'insw', 'insd', 'outsb', 'outsw', 'outsd', 'sldt', 'str', 'lds', 'les', 'lfs',
               'lgs', 'lss', 'into', 'iret', 'iretd', 'retf', 'hlt', 'lcall', 'ljmp', 'arpl', 'bound', 'aaa', 'aas',
               'daa', 'das', 'aam', 'aad', 'salc', 'cli', 'sti', 'int1', 'lar', 'lsl', 'lgdt', 'sgdt', 'lidt', 'sidt',
               'enter', 'icebp'}
ESP_WRITERS = ('add', 'sub', 'and', 'mov', 'lea', 'push', 'pop', 'cmp', 'test', 'xchg')
TRUSTED = ('entry point', 'call', 'configured', 'jump')
NO_RETURN_IMPORTS = ('ExitProcess', 'ExitThread', 'FreeLibraryAndExitThread', 'FatalAppExitA', 'FatalExit')
MAX_TABLE = 1024
OBJECT_SIZE = 256
POINTER_RUN = 3

FREE, START, BODY, DATA = 0, 1, 2, 3


def inside(starts, items, address):
    i = bisect.bisect_right(starts, address) - 1
    return i >= 0 and items[starts[i]] > address


def mnemonic_of(ins):
    return ins.mnemonic.split()[-1]


def is_jump(m):
    return m == 'jmp' or m in LOOPS or (m.startswith(JCC_PREFIX) and m != 'jmp')


SUBREGISTERS = {'al': 'eax', 'ah': 'eax', 'ax': 'eax', 'cl': 'ecx', 'ch': 'ecx', 'cx': 'ecx', 'dl': 'edx',
                'dh': 'edx', 'dx': 'edx', 'bl': 'ebx', 'bh': 'ebx', 'bx': 'ebx', 'si': 'esi', 'di': 'edi',
                'bp': 'ebp', 'sp': 'esp'}


def full_register(name):
    return SUBREGISTERS.get(name, name)


def operand_key(ins, op):
    if op.type == X.X86_OP_REG:
        return ins.reg_name(op.reg)
    if op.type == X.X86_OP_MEM:
        m = op.mem
        return ('mem', m.segment, m.base, m.index, m.scale, m.disp)
    return ('imm', op.imm)


def ins_writes(ins):
    _, written = ins.regs_access()
    result = set(full_register(ins.reg_name(r)) for r in written)
    for op in ins.operands:
        if op.type == X.X86_OP_MEM and op.access & 2:
            result.add(operand_key(ins, op))
    return result


class Table:
    def __init__(self, address, end, targets, bounded, start=None):
        self.address = address
        self.start = address if start is None else start
        self.end = end
        self.targets = targets
        self.bounded = bounded


class Discovery:
    def __init__(self, image, cs, log=print, no_return=()):
        self.image = image
        self.cs = cs
        self.log = log
        self.decoded = {}
        self.code_section = image.code_sections[0] if image.code_sections else None
        self.no_return_slots = set(i.iat_address for i in image.imports if i.name in NO_RETURN_IMPORTS)
        self.declared_no_return = set(no_return)
        self.no_return = set(no_return)
        self.reset()

    def reset(self):
        self.tables = {}
        self.index_tables = {}
        self.data_refs = set()
        self.entries = set()
        self.origin = {}
        self.code = set()
        self.rejected = {}
        self.code_refs = {}
        self.data_pointers = {}
        self.string_pointers = {}
        self.jump_targets = set()
        self.flow_targets = set()
        self.owner = {}
        self.conflicts = []
        self.trusted_overlaps = []
        self.displaced = set()
        self.objects = {}
        s = self.code_section
        self.map = bytearray(max(s.virtual_size, s.raw_size) if s else 0)

    def instruction(self, address):
        if address not in self.decoded:
            ins = None
            if self.image.is_code(address):
                for ins in self.cs.disasm(self.image.read(address, 16), address, count=1):
                    break
            self.decoded[address] = ins
        return self.decoded[address]

    def map_index(self, address):
        s = self.code_section
        return address - s.address if s and s.address <= address < s.address + len(self.map) else None

    def mark(self, start, size, kind):
        i = self.map_index(start)
        if i is None:
            return
        if kind == START:
            if self.map[i] != DATA:
                self.map[i] = START
            for j in range(i + 1, min(i + size, len(self.map))):
                if self.map[j] == FREE:
                    self.map[j] = BODY
        else:
            for j in range(i, min(i + size, len(self.map))):
                self.map[j] = kind

    def byte_class(self, address):
        i = self.map_index(address)
        return self.map[i] if i is not None else None

    def instruction_at(self, address):
        for s in range(address, address - 16, -1):
            if s in self.code and s + self.decoded[s].size > address:
                return s
        return None

    def switch_bound(self, jmp, function):
        tracked = jmp.reg_name(jmp.operands[0].mem.index)
        previous = sorted(a for a in function if a < jmp.address)[-10:]
        index_table = None
        limit_register = None
        for a in reversed(previous):
            ins = function[a]
            if ins is None:
                return None
            m = mnemonic_of(ins)
            ops = ins.operands
            first = operand_key(ins, ops[0]) if ops else None
            if m in ('ja', 'jae', 'jb', 'jbe', 'jg', 'jge', 'jl', 'jle', 'je', 'jne'):
                continue
            if m == 'xor' and len(ops) == 2 and first == operand_key(ins, ops[1]):
                continue
            if m in ('mov', 'movzx') and ops[0].type == X.X86_OP_REG and ops[1].type == X.X86_OP_MEM \
                    and ops[1].size == 1 and full_register(first) == tracked and index_table is None:
                table = ops[1].mem.disp & 0xffffffff
                registers = [r for r in (ops[1].mem.base, ops[1].mem.index) if r]
                if not self.image.is_code(table) or len(registers) != 1:
                    return None
                index_table = table
                tracked = ins.reg_name(registers[0])
                continue
            if m == 'mov' and ops[0].type == X.X86_OP_REG and first == tracked:
                tracked = operand_key(ins, ops[1])
                continue
            if m == 'cmp' and ops[1].type == X.X86_OP_REG and first == tracked and limit_register is None:
                limit_register = ins.reg_name(ops[1].reg)
                continue
            limit = None
            if m in ('cmp', 'and') and ops[1].type == X.X86_OP_IMM and first == tracked and limit_register is None:
                limit = ops[1].imm & 0xffffffff
            elif m == 'mov' and ops[1].type == X.X86_OP_IMM and first == limit_register:
                limit = ops[1].imm & 0xffffffff
            if limit is not None:
                count = limit + 1
                if index_table is not None:
                    self.index_tables[index_table] = count
                    data = self.image.read(index_table, count)
                    return max(data) + 1 if data else None
                return count
            if tracked in ins_writes(ins) or limit_register in ins_writes(ins):
                return None
        return None

    def table_entry(self, address, table_start, function):
        if address != table_start and (address in self.tables or address in self.index_tables
                                       or address in self.data_refs):
            return None
        if any(self.byte_class(address + k) in (START, BODY) for k in range(4)):
            return None
        for s in range(address - 15, address + 4):
            ins = function.get(s)
            if ins is not None and s + ins.size > address:
                return None
        value = self.image.dword(address)
        if value is None or not self.image.is_code(value) or self.instruction(value) is None:
            return None
        return value

    def table(self, jmp, function):
        op = jmp.operands[0]
        address = op.mem.disp & 0xffffffff
        if address in self.tables:
            return self.tables[address]
        bound = self.switch_bound(jmp, function)
        targets = []
        start = a = address
        limit = bound if bound is not None else MAX_TABLE
        while (a - address) // 4 < limit:
            value = self.table_entry(a, start, function)
            if value is None:
                if bound is not None and not targets:
                    a += 4
                    start = a
                    continue
                break
            targets.append(value)
            a += 4
        if bound is not None and (a - address) // 4 < bound:
            self.log('warning: table 0x%x: %d code entries, the switch bound says %d'
                     % (address, len(targets), bound))
        if not targets:
            start = a = address
            b = address - 4
            while len(targets) < (bound or MAX_TABLE):
                value = self.table_entry(b, b, function)
                if value is None:
                    break
                targets.insert(0, value)
                start = b
                b -= 4
            if targets:
                self.log('note: table 0x%x indexed downwards from 0x%x, %d entries' % (start, address, len(targets)))
        t = Table(address, a, targets, bound is not None, start)
        self.tables[address] = t
        return t

    def is_table_jump(self, ins):
        if mnemonic_of(ins) != 'jmp' or ins.operands[0].type != X.X86_OP_MEM:
            return False
        m = ins.operands[0].mem
        return not m.base and m.index and m.scale == 4 and not m.segment and self.image.is_code(m.disp & 0xffffffff)

    def calls_no_return(self, ins):
        op = ins.operands[0]
        if op.type == X.X86_OP_IMM:
            return (op.imm & 0xffffffff) in self.no_return
        if op.type == X.X86_OP_MEM and not op.mem.base and not op.mem.index and not op.mem.segment:
            return (op.mem.disp & 0xffffffff) in self.no_return_slots
        return False

    def walk(self, entry, tails=frozenset()):
        function = {}
        calls = set()
        code_refs = {}
        work = [entry]
        while work:
            address = work.pop()
            while address not in function:
                ins = self.instruction(address)
                function[address] = ins
                if ins is None:
                    break
                m = mnemonic_of(ins)
                for op in ins.operands:
                    if op.type == X.X86_OP_MEM and op.mem.disp and not op.mem.segment:
                        disp = op.mem.disp & 0xffffffff
                        if self.image.is_code(disp) and not (m in ('jmp', 'call') and self.is_table_jump(ins)):
                            self.data_refs.add(disp)
                    if op.type == X.X86_OP_IMM and not is_jump(m) and m != 'call':
                        value = op.imm & 0xffffffff
                        if op.size == 4 and self.image.is_code(value):
                            code_refs.setdefault(value, set()).add(ins.address)
                if m == 'call':
                    op = ins.operands[0]
                    if op.type == X.X86_OP_IMM:
                        calls.add(op.imm & 0xffffffff)
                    if self.calls_no_return(ins):
                        break
                elif is_jump(m):
                    op = ins.operands[0]
                    if op.type == X.X86_OP_IMM:
                        target = op.imm & 0xffffffff
                        if target == entry or target not in tails:
                            work.append(target)
                    elif self.is_table_jump(ins):
                        self.data_refs.discard(op.mem.disp & 0xffffffff)
                        for target in self.table(ins, function).targets:
                            work.append(target)
                    if m == 'jmp':
                        break
                if m in STOPS:
                    break
                address = ins.address + ins.size
                if address in tails and address != entry:
                    break
        return function, calls, code_refs

    def data_items(self):
        items = {}
        for t in self.tables.values():
            if t.end > t.start:
                items[t.start] = max(items.get(t.start, 0), t.end)
        for a, count in self.index_tables.items():
            items[a] = max(items.get(a, 0), a + (count or 1))
        return items

    def in_data(self, address):
        return address in self.data_refs or self.byte_class(address) == DATA

    def covered(self):
        items = self.data_items()
        for a in self.code:
            items[a] = max(items.get(a, 0), a + self.decoded[a].size)
        return items

    def mark_data(self):
        for start, end in self.data_items().items():
            self.mark(start, end - start, DATA)

    def accept(self, entry, why, function):
        self.entries.add(entry)
        self.origin[entry] = why
        overlapped = set()
        for a, ins in function.items():
            if ins is None or a in self.code:
                continue
            for k in range(ins.size):
                if self.byte_class(a + k) in (START, BODY):
                    overlapped.add(self.instruction_at(a + k))
            self.code.add(a)
            self.owner[a] = entry
            self.mark(a, ins.size, START)
            m = mnemonic_of(ins)
            if is_jump(m):
                op = ins.operands[0]
                if op.type == X.X86_OP_IMM:
                    (self.jump_targets if m == 'jmp' else self.flow_targets).add(op.imm & 0xffffffff)
                elif self.is_table_jump(ins):
                    self.flow_targets.update(self.tables[op.mem.disp & 0xffffffff].targets)
            if m not in STOPS and not (m == 'call' and self.calls_no_return(ins)):
                self.flow_targets.add(a + ins.size)
        self.mark_data()
        overlapped.discard(None)
        if overlapped:
            self.conflicts.append((entry, overlapped))

    def tail_targets(self):
        return sorted(t for t in self.jump_targets - self.flow_targets - self.entries if t in self.code)

    def note_objects(self, function):
        for ins in function.values():
            if ins is None:
                continue
            for op in ins.operands:
                if op.type != X.X86_OP_IMM or op.size != 4:
                    continue
                value = op.imm & 0xffffffff
                s = self.image.section_of(value)
                if value % 4 and s is not None and not s.code:
                    self.objects.setdefault(value, set()).add(ins.address)

    def object_fields(self):
        fields = {}
        for start in self.objects:
            run = False
            for a in range(start, start + OBJECT_SIZE, 4):
                value = self.image.dword(a)
                if value is not None and self.image.is_code(value):
                    fields.setdefault(value, set()).add(a)
                    run = True
                elif run:
                    break
        return fields

    def in_pointer_table(self, entry):
        def code_start(value):
            return value is not None and (value in self.entries or self.byte_class(value) == START)

        for address in self.data_pointers.get(entry, ()):
            low = high = address
            while code_start(self.image.dword(low - 4)):
                low -= 4
            while code_start(self.image.dword(high + 4)):
                high += 4
            values = [self.image.dword(a) for a in range(low, high + 4, 4)]
            if len(values) >= POINTER_RUN and len(set(v for v in values if v in self.entries) - {entry}) >= 2:
                return True
        return False

    def validate(self, entry, why):
        displaced = set()
        table = why == 'data pointer' and self.in_pointer_table(entry)

        def displaces(address):
            start = self.instruction_at(address) if address not in self.entries else address
            owner = address if address in self.entries else self.owner.get(start)
            if why == 'code pointer' and owner is not None and self.origin.get(owner) == 'data pointer':
                displaced.add(owner)
                return True
            return False

        cls = self.byte_class(entry)
        if cls in (START, BODY) and not (cls == START and table) and not displaces(entry):
            return 'interior' if cls == START else 'misaligned'
        if cls == DATA or entry in self.data_refs:
            return 'data'
        function, _, _ = self.walk(entry, frozenset(self.entries))
        if any(ins is None for ins in function.values()):
            return 'undecodable'
        ordered = sorted(function)
        if any(a + function[a].size > b for a, b in zip(ordered, ordered[1:])):
            return 'overlaps'
        for a, ins in function.items():
            if table and a in self.code:
                continue
            m = mnemonic_of(ins)
            if m in IMPLAUSIBLE or (m in ('int3', 'nop') and a == entry):
                return 'implausible'
            if ins.operands and ins.operands[0].type == X.X86_OP_REG and ins.reg_name(ins.operands[0].reg) == 'esp' \
                    and m not in ESP_WRITERS:
                return 'implausible'
            for k in range(ins.size):
                c = self.byte_class(a + k)
                if c == DATA:
                    return 'data'
                if c is not None and c != FREE and not displaces(a + k):
                    return 'merges' if k == 0 and c == START else 'overlaps'
            if m in STOPS:
                continue
            if m == 'call' and self.calls_no_return(ins):
                continue
            following = a + ins.size
            if following in self.entries and not table and not displaces(following):
                return 'runs into an entry'
        self.displaced |= displaced
        return None

    def closure(self, seeds, origin):
        work = [(a, origin) for a in reversed(seeds)]
        count = 0
        while work:
            entry, why = work.pop()
            if entry in self.entries:
                continue
            if why not in TRUSTED and (entry in self.rejected or entry in self.blacklist):
                continue
            self.rejected.pop(entry, None)
            if why not in TRUSTED:
                saved = (dict(self.tables), dict(self.index_tables), set(self.data_refs))
                reason = self.validate(entry, why)
                self.tables, self.index_tables, self.data_refs = saved
                if reason:
                    self.rejected[entry] = (why, reason)
                    continue
            function, calls, code_refs = self.walk(entry)
            self.accept(entry, why, function)
            self.note_objects(function)
            count += 1
            for value, sites in code_refs.items():
                self.code_refs.setdefault(value, set()).update(sites)
            work += [(t, 'call') for t in sorted(calls, reverse=True)]
        return count

    def scan_data_pointers(self):
        def printable(b):
            return 32 <= b < 127

        def utf16(d):
            return printable(d[0]) and not d[1] and printable(d[2]) and not d[3]

        def word(d):
            return not d[3] and all(printable(b) or not b for b in d[:3]) and printable(d[0])

        def shorts(d):
            return int.from_bytes(d[:2], 'little') < 0x400 and int.from_bytes(d[2:], 'little') < 0x400

        pointers = {}
        self.string_pointers = {}
        for s in self.image.sections:
            if s.code:
                continue
            data = s.data
            for offset in range(0, len(data) - 3, 4):
                value = int.from_bytes(data[offset:offset + 4], 'little')
                if self.image.is_code(value):
                    before = data[offset - 4:offset] if offset >= 4 else b'\0\0\0\0'
                    this = data[offset:offset + 4]
                    after = data[offset + 4:offset + 8].ljust(4, b'\0')
                    text = all(printable(b) for b in before) or (utf16(before) and utf16(this))
                    if value % 16 and not text:
                        near = [int.from_bytes(x, 'little') for x in (before, after)]
                        text = (word(this) and any(word(x) for x in (before, after))
                                and not any(self.image.is_code(x) for x in near)) or \
                            (shorts(before) and shorts(this) and shorts(after))
                    target = self.string_pointers if text else pointers
                    target.setdefault(value, set()).add(s.address + offset)
        return pointers

    def resolve_conflicts(self):
        bad = set()
        for entry, sites in self.conflicts:
            owners = set(self.owner[a] for a in sites)
            if self.origin.get(entry) in TRUSTED and all(self.origin[o] not in TRUSTED for o in owners):
                bad |= owners
            else:
                self.trusted_overlaps.append((entry, sorted(owners)))
        return bad

    def discover(self, extra_entries=()):
        self.blacklist = {}
        for rounds in range(1, 30):
            self.reset()
            self.closure([self.image.entry_point], 'entry point')
            self.closure(list(extra_entries), 'configured')
            self.data_pointers = self.scan_data_pointers()
            while True:
                self.rejected = {}
                new = self.closure(self.tail_targets(), 'jump')
                new += self.closure(sorted(v for v in self.code_refs if v not in self.entries), 'code pointer')
                for value, sites in self.object_fields().items():
                    self.data_pointers.setdefault(value, set()).update(sites)
                new += self.closure(sorted(v for v in self.data_pointers if v not in self.entries), 'data pointer')
                if not new:
                    break
            no_return = self.find_no_return()
            self.drop_data_entries()
            bad = self.resolve_conflicts()
            for e in bad:
                self.blacklist[e] = (self.origin[e], 'overlaps call-reached code')
            for e in self.displaced - bad:
                self.blacklist[e] = (self.origin[e], 'in the way of a code pointer')
            if no_return <= self.no_return and not bad and not self.displaced:
                break
            self.no_return |= no_return
        for e, reason in self.blacklist.items():
            self.rejected[e] = reason
        self.rounds = rounds
        self.address_taken = set(e for e in self.entries if e in self.code_refs or e in self.data_pointers
                                 or e in self.string_pointers)
        self.address_taken.add(self.image.entry_point)

    def find_no_return(self):
        tails = frozenset(self.entries)
        exits = {}
        for e in self.entries:
            if e in self.declared_no_return:
                exits[e] = set()
                continue
            function, _, _ = self.walk(e, tails)
            returns = False
            follow = set()
            for a, ins in function.items():
                if ins is None:
                    continue
                m = mnemonic_of(ins)
                if m in ('ret', 'retf', 'iretd'):
                    returns = True
                    break
                if is_jump(m):
                    op = ins.operands[0]
                    if op.type == X.X86_OP_IMM:
                        target = op.imm & 0xffffffff
                        if target in tails and target != e:
                            follow.add(target)
                    elif not self.is_table_jump(ins):
                        if op.type == X.X86_OP_MEM and not op.mem.base and not op.mem.index \
                                and (op.mem.disp & 0xffffffff) in self.no_return_slots:
                            continue
                        returns = True
                        break
                if m == 'call' and self.calls_no_return(ins):
                    continue
                if m not in STOPS and ins.address + ins.size in tails and ins.address + ins.size != e:
                    follow.add(ins.address + ins.size)
            exits[e] = True if returns else follow
        returning = set(e for e, x in exits.items() if x is True)
        changed = True
        while changed:
            changed = False
            for e, x in exits.items():
                if e not in returning and x is not True and x & returning:
                    returning.add(e)
                    changed = True
        return (set(self.entries) - returning) | self.declared_no_return

    def drop_data_entries(self):
        for e in sorted(self.entries):
            if self.in_data(e) and self.origin[e] not in TRUSTED:
                self.log('warning: entry 0x%x (%s) lies in a jump table, dropped' % (e, self.origin[e]))
                self.entries.discard(e)

    def gaps(self):
        result = []
        s = self.code_section
        if s is None:
            return result
        start = None
        for i, c in enumerate(self.map):
            if c == FREE:
                if start is None:
                    start = i
            elif start is not None:
                result.append((s.address + start, s.address + i))
                start = None
        if start is not None:
            result.append((s.address + start, s.address + len(self.map)))
        trimmed = []
        for start, stop in result:
            data = self.image.read(start, stop - start)
            first = next((i for i, b in enumerate(data) if b not in PADDING + (0,)), None)
            if first is not None:
                trimmed.append((start + first, stop))
        return trimmed

    def subroutine(self, entry):
        tails = frozenset(self.entries)
        function, calls, _ = self.walk(entry, tails)
        sub = Subroutine(entry)
        ordered = sorted(function)
        instructions = []
        for i, address in enumerate(ordered):
            ins = function[address]
            if ins is None:
                ins = FakeTrapInstruction(address)
                instructions.append(ins)
                continue
            instructions.append(ins)
            m = mnemonic_of(ins)
            if m == 'call' and ins.operands[0].type == X.X86_OP_IMM:
                sub.calls.append((ins.address, ins.operands[0].imm & 0xffffffff))
            if is_jump(m):
                op = ins.operands[0]
                if op.type == X.X86_OP_IMM:
                    target = op.imm & 0xffffffff
                    if target in function and (target == entry or target not in tails):
                        sub.static_labels.append((ins.address, target))
                elif self.is_table_jump(ins):
                    ins.potential_destinations = self.tables[op.mem.disp & 0xffffffff].targets
                    for target in ins.potential_destinations:
                        sub.dynamic_labels.append((ins.address, target))
            if m in STOPS:
                continue
            if m == 'call' and self.calls_no_return(ins):
                instructions.append(FakeTrapInstruction(ins.address, 'no-return call returned'))
                continue
            fallthrough = ins.address + ins.size
            following = ordered[i + 1] if i + 1 < len(ordered) else None
            if following != fallthrough:
                instructions.append(FakeJmpInstruction(ins.address, fallthrough))
                if fallthrough in function and fallthrough not in tails:
                    sub.static_labels.append((ins.address, fallthrough))
        sub.instructions = instructions
        return sub
