"""Rebases a PE DLL the way the Windows loader does: applies its base relocations for a new image base.

Usage: rebase_dll.py <in.dll> <new base hex> <out.dll>
"""
import struct, sys


def rebase(data, base):
    b = bytearray(data)
    u32 = lambda o: struct.unpack_from('<I', b, o)[0]
    u16 = lambda o: struct.unpack_from('<H', b, o)[0]
    pe = u32(60); opt = pe + 24
    old = u32(opt + 28); delta = (base - old) & 0xffffffff
    sections = [struct.unpack_from('<IIII', b, opt + u16(pe + 20) + 40 * i + 8) for i in range(u16(pe + 6))]

    def offset(rva):
        for vsize, va, rsize, raw in sections:
            if va <= rva < va + max(vsize, rsize):
                return raw + rva - va
        raise ValueError(hex(rva))
    rva, size = u32(opt + 96 + 5 * 8), u32(opt + 96 + 5 * 8 + 4)
    at, end, count = offset(rva), offset(rva) + size, 0
    while at < end and u32(at + 4):
        page, block = u32(at), u32(at + 4)
        for e in range(at + 8, at + block, 2):
            kind, low = u16(e) >> 12, u16(e) & 0xfff
            if kind == 3:
                o = offset(page + low)
                struct.pack_into('<I', b, o, (u32(o) + delta) & 0xffffffff); count += 1
            elif kind:
                raise ValueError('relocation type %d' % kind)
        at += block
    struct.pack_into('<I', b, opt + 28, base)
    return bytes(b), count


if __name__ == '__main__':
    out, n = rebase(open(sys.argv[1], 'rb').read(), int(sys.argv[2], 16))
    open(sys.argv[3], 'wb').write(out)
    print('%s: %d relocations applied for base %s' % (sys.argv[3], n, sys.argv[2]))
