"""Translates the user's own SuperChix '76 (CD edition) binaries to C++ with the recompiler of UG1VITA (MIT).

Usage: generate_sc76.py --module sc76|d5use|d5usex|disw8r --game <dir of the installed files> --out <dir>

Only the configuration differs from recompiler/generate.py. The game's bytes are translated as they are: no patches.
The DLLs are first rebased below the guest heap, as the Windows loader would (rebase_dll.py).
"""
import argparse, hashlib, os, re, struct, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'recompiler'))
sys.path.insert(0, HERE)
tempfile.tempdir = os.path.join(HERE, 'tmp')
import generate as g
from rebase_dll import rebase

MODULES = {
    # name: (file in the game folder, SHA-256, new base or None, entries that data points at but nothing calls)
    'sc76': ('HotChix2.exe', '37ae3161d8b66542c0eb39e94269877f5f284660bcd0cbe52371891486175437', None,
             [0x4a0a70, 0x4a0d50]),     # CRT x87 dispatch descriptors inside the code section
    'd5use': ('D5use.dll.file29', '735b07dd8e5c9eb2', 0x500000, []),
    'd5usex': ('d5usex.dll', 'd06d14673b0c2ddb', 0x570000, []),
    'disw8r': ('disw8R.dll', '0c297072f80a3751', 0x5c0000, []),     # software renderer of the shadow textures
}


# Code that only works with the x87 in single precision, the mode Direct3D leaves it in: the tyre forces (4463b0) limit a force to
# the grip, store it, and take the root of grip^2 - force^2, which is below zero when the stored value was rounded up. The rest
# runs in double precision, which is the faster and safer choice here.
SINGLE_PRECISION = {'sc76': [(0x4463b0, 0x446cb0)]}

# The functions that take the time of a picture (profile=1, src/port/functiontrace.cpp) and only draw: transforming, clipping
# and lighting vertices, shadows, dust, the display. They work on floats in structures, always at multiples of four (checked
# with build.py --check-alignment), and far from the ends of a float's range, so they are translated in single precision. That is
# the mode Direct3D leaves the x87 of a PC in anyway.
FAST = {'sc76': [
    0x46bc00, 0x458c90, 0x457b60, 0x4590d0, 0x498af0, 0x498c90, 0x494f70, 0x46a4f0, 0x4668b0, 0x4675c0, 0x460960, 0x469720,
    0x494d10, 0x4585e0, 0x466d30, 0x4589d0, 0x466460, 0x495450, 0x444350, 0x471b30, 0x441710, 0x457af0, 0x4366f0, 0x46ce30,
    0x468480, 0x413450, 0x460470, 0x4081f0, 0x46a600, 0x45d860, 0x4594f0, 0x458140, 0x460a90, 0x48a7a0, 0x46bd20, 0x45ca80,
    0x45faf0, 0x459340, 0x4083d0, 0x458820, 0x458080, 0x457c20, 0x4447b0, 0x4580e0, 0x46be00, 0x469960, 0x413210, 0x441630,
    0x442130, 0x418940, 0x4130e0, 0x459a10, 0x458b40,
    0x46bba0, 0x46eca0, 0x46d350, 0x46d4d0, 0x46bfb0,
    0x46a010, 0x4699a0, 0x469cb0, 0x45fbd0, 0x45fb40]}        # matrices and vectors, for the physics as well
# Called for every vertex: compiled into the callers. And the C library's conversion to an integer, done on the spot.
INLINE = {'sc76': [0x46bc00, 0x46bba0, 0x46d350]}
FTOL = {'sc76': [0x4a0f3c]}
# Written natively, with the same results: src/port/fastdraw.cpp, fastlight.cpp, fastlamps.cpp, fastworld.cpp, fastload.cpp.
NATIVE = {'sc76': [0x458c90, 0x4590d0, 0x466460, 0x4668b0, 0x466d30,
                   0x460960, 0x469720, 0x46a4f0, 0x46a600, 0x459340, 0x494f70, 0x460470, 0x46a010, 0x4699a0, 0x469cb0, 0x4081f0, 0x4083d0,
                   0x46eca0, 0x43b1f0, 0x46b860, 0x46b9d0, 0x46d4d0, 0x4447b0, 0x486a60,
                   # loading: fastload.cpp
                   0x43aef0, 0x43b190, 0x454be0, 0x462bc0, 0x463e10, 0x464450, 0x46b390, 0x46b4a0, 0x46f2b0, 0x472aa0, 0x48a930, 0x417a30, 0x45d200]}


def exports(data):
    """Addresses of the functions a PE file exports: the game finds them by name, so no code or data points at them."""
    pe = struct.unpack_from('<I', data, 60)[0]
    count, optional = struct.unpack_from('<H', data, pe + 6)[0], pe + 24
    base, directory = struct.unpack_from('<I', data, optional + 28)[0], struct.unpack_from('<I', data, optional + 96)[0]
    table = optional + struct.unpack_from('<H', data, pe + 20)[0]
    sections = [struct.unpack_from('<IIII', data, table + 40 * i + 8) for i in range(count)]
    offset = lambda rva: next(raw + rva - va for size, va, size_raw, raw in sections if va <= rva < va + max(size, size_raw))
    if not directory:
        return []
    functions, addresses = (struct.unpack_from('<I', data, offset(directory) + o)[0] for o in (20, 28))
    return sorted(set(base + a for a in struct.unpack_from('<%dI' % functions, data, offset(addresses)) if a))


def seed(entries):
    """The exported functions become starting points of the code search, callable through pointers."""
    discover = g.discover.Discovery.discover
    def seeded(self, extra_entries=()):
        discover(self, list(extra_entries) + entries)
        self.address_taken.update(entries)
    g.discover.Discovery.discover = seeded


def to_library(path, base):
    """The generated application class of a DLL becomes a function that registers it in the running application. Its
    import shims get pseudo-addresses in the DLL's own header page instead of the executable's."""
    s = open(path, encoding='utf-8').read()
    s, n = re.subn(r'Application::Application\(const char\* appName, const std::vector<win32::Section>& sections\)\s*'
                   r':\s*WinApplication\(appName, layout::imageBase, sections\)\s*\{\s*reserveMethods\(\d+\);',
                   'void registerModule(win32::WinApplication& app)\n{', s)
    s, m = re.subn(r'void Application::execute\(\)\s*\{[^}]*\}', '', s)
    assert n == 1 and m == 1, (n, m)
    head, body = s.split('void registerModule(win32::WinApplication& app)', 1)
    body = re.sub(r'(?<![\w.>])(getMemory<|registerMethod\()', r'app.\1', body)
    body = re.sub(r'0x00400([a-f][0-9a-f]{2})\b', lambda m: '0x%08x' % (base + int(m.group(1), 16)), body)
    open(path, 'w', encoding='utf-8').write(head + 'void registerModule(win32::WinApplication& app)' + body)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--module', required=True, choices=MODULES)
    p.add_argument('--game', required=True)
    p.add_argument('--out', required=True)
    a = p.parse_args()
    name, sha, base, not_indirect = MODULES[a.module]
    data = open(os.path.join(a.game, name), 'rb').read()
    if not hashlib.sha256(data).hexdigest().startswith(sha):
        sys.exit('%s is not the CD edition file' % name)
    stage = os.path.join(HERE, 'tmp', 'bin_' + a.module)
    os.makedirs(stage, exist_ok=True)
    if base is not None:
        data, n = rebase(data, base)
        name = a.module + '.dll'
        print('%s: %d relocations applied for base 0x%x' % (name, n, base))
    open(os.path.join(stage, name), 'wb').write(data)
    g.EXE_NAME, g.EXE_SHA256, g.MODULE = name, hashlib.sha256(data).hexdigest(), a.module
    g.GENERATED_FILE = re.compile(r'^%s(\.[0-9a-f]+)?\.(cpp|h)$|^%s_(layout|inline)\.h$' % (a.module, a.module))
    g.NO_RETURN, g.NATIVE_OVERRIDES, g.PATCHES, g.MUTABLE_CONSTANTS = [], NATIVE.get(a.module, []), [], []
    g.NOT_INDIRECT, g.JUMP_TARGETS, g.SIMD_GATED = not_indirect, {}, []
    g.bankcode.write = lambda *x, **k: None      # NFS audio banks only
    import disasm.codegen.fpu as fpu
    fpu.SINGLE_PRECISION[:] = SINGLE_PRECISION.get(a.module, [])
    fpu.FAST.update(FAST.get(a.module, []))
    fpu.FTOL[:] = FTOL.get(a.module, [])
    g.writer.INLINE.update(INLINE.get(a.module, []))
    if base is not None:
        seed(exports(data))
        write = g.writer.Writer.write
        def patched(self):
            write(self)
            to_library(os.path.join(tempfile_stage(self), a.module + '.cpp'), base)
        def tempfile_stage(w):
            return next(v for v in vars(w).values() if isinstance(v, str) and os.path.isdir(v))
        g.writer.Writer.write = patched
    sys.argv = ['generate.py', '--binaries', stage, '--out', a.out, '--analysis',
                os.path.join(HERE, 'analysis_%s.json' % a.module)]
    g.main()


if __name__ == '__main__':
    main()
