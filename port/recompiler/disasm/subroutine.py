from capstone import x86


class FakeJmpInstruction:
    class Operand:
        def __init__(self, address):
            self.type = x86.X86_OP_IMM
            self.imm = address
            self.size = 4

    def __init__(self, instruction_address, jump_address):
        self.prefix = [0, 0, 0, 0]
        self.bytes = b'\xca\xca'
        self.opcode = b'\xca\xca'
        self.mnemonic = 'jmp'
        self.op_str = '0x%x' % jump_address
        self.operands = [self.Operand(jump_address)]
        self.address = instruction_address
        self.size = 0
        self.eflags = 0

    def regs_access(self):
        return ([], [])


class FakeTrapInstruction:
    def __init__(self, address, reason='undecodable'):
        self.prefix = [0, 0, 0, 0]
        self.bytes = b'\xcc'
        self.opcode = b'\xcc'
        self.mnemonic = 'int3'
        self.op_str = '(%s)' % reason
        self.reason = reason
        self.operands = []
        self.address = address
        self.size = 0
        self.eflags = 0

    def regs_access(self):
        return ([], [])


class Subroutine:
    def __init__(self, entry):
        self.entry = entry
        self.instructions = []
        self.calls = []
        self.static_labels = []
        self.dynamic_labels = []

    def get_entry_point(self):
        return self.entry
