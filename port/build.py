"""Builds the port for the Vita with VitaSDK: build.py [--release] [--objects-only] [--only <substring>] [-j N] [--game-files <folder>]

generated/  translated game code (-O1, with --release -O2), src/  runtime and port code (-O2), shaders/gxp  embedded as C arrays.
Objects are rebuilt when a source or a header it includes changed, or the command that compiles it (kept beside it, .cmd).

With --release the compiler uses the counts in build/profile/, if they are there: how often each branch was taken in test runs
(tests/train.sh makes them with --count). Code that runs for every picture then lies together, which saves the processor waits
for instructions. The results stay the same.

build/sc76.vpk never holds game files. --game-files <folder> makes build/sc76_with_game.vpk as well, with the game files of that
folder (an installed CD edition with the image of the CD, as ux0:data/SuperChix76/ holds them) in app0:SuperChix76/. Such an
installer contains the game: only for the owner's own Vita, never for a release.
"""
import argparse, concurrent.futures as cf, glob, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); os.chdir(HERE)
SDK = os.path.join(HERE, '..', 'tools', 'vitasdk'); BIN = os.path.join(SDK, 'bin', '')
ENV = dict(os.environ, VITASDK=SDK, TMPDIR=os.path.join(HERE, 'tmp'))
ARCH = '-march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=hard'.split()
COMMON = ARCH + ('-fno-math-errno -fno-exceptions -fno-asynchronous-unwind-tables -fno-unwind-tables -ffunction-sections '
                 '-fdata-sections -MMD -DVITA -D__vita__ -DWITH_MMX -Iinclude -Isrc').split()
VERSION = (0, 5)                                  # of the port: the log and the LiveArea show it. The release tag is v0.5
CXX = ['-std=gnu++17']
GEN = ['-O1', '-w', '-fno-tree-slp-vectorize', '-Igenerated/sc76', '-Igenerated/d5use', '-Igenerated/d5usex', '-Igenerated/disw8r']
# Icon and LiveArea: the ones made of the game's pictures (scripts/livearea.py, for the owner's own use), else neutral drawings.
ART = ('../livearea/', 'assets/')
JPEG = 'src/third_party/jpeg/'                    # libjpeg-turbo, unchanged; files that others include are no sources
INCLUDED = ('jdcolext.c', 'jdcol565.c', 'jdmrgext.c', 'jdmrg565.c', 'jstdhuff.c', 'jdcolext-neon.c', 'jdmrgext-neon.c')
SKIP = ('src/platform/pgo_writer', 'src/lib/winapi/imports.cpp')
PROFILE = 'build/profile/'                        # one .gcda for each object of a counting build
COUNT = []      # --count: a build that counts (src/platform/pgo_gcov.cpp writes ux0:data/SuperChix76/sc76.gcov), in build/count/
COUNTING = ['-fprofile-generate', '-fno-profile-values', '-fprofile-update=single', '-fprofile-info-section=gcov_info', '-DNFSU_PGO_GENERATE',
            '-DNFSU_PGO_GCOV', '-DNFSU_PGO_BUILD_DIR="%s/build/count"' % HERE]
COUNTED = ['-fno-profile-values', '-fprofile-partial-training', '-Wno-missing-profile', '-Wno-coverage-mismatch']
# What the compiler would add for the counts and what makes the code longer: the processor waits for instructions enough as it is.
SHORT = ['-fno-unroll-loops', '-fno-peel-loops', '-fno-tracer', '-fno-split-loops', '-fno-unswitch-loops']
LIBS = ('-lstdc++ -lSceGxm_stub -lSceDisplay_stub -lSceCtrl_stub -lSceTouch_stub -lSceCommonDialog_stub -lSceAppUtil_stub '
        '-lSceAudio_stub -lScePower_stub -lSceRtc_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceSysmem_stub '
        '-lSceProcessmgr_stub -lc -lm').split()


def stale(obj, src, cmd, counts):
    if counts and os.path.exists(obj) and os.path.getmtime(counts) > os.path.getmtime(obj): return True
    if not os.path.exists(obj) or not os.path.exists(obj[:-2] + '.cmd') or open(obj[:-2] + '.cmd').read() != cmd: return True
    t = os.path.getmtime(obj); dep = obj[:-2] + '.d'; files = [src]
    if os.path.exists(dep):
        files += [f for f in open(dep).read().replace('\\\n', ' ').split(':', 1)[-1].split()]
    return any(not os.path.exists(f) or os.path.getmtime(f) > t for f in files)


def shaders():
    os.makedirs('build/shaders', exist_ok=True); out = []
    for f in sorted(glob.glob('shaders/gxp/*.gxp')):
        name = os.path.basename(f)[:-4]; c = 'build/shaders/%s_gxp.c' % name; out.append(c)
        if os.path.exists(c): continue
        d = open(f, 'rb').read()
        open(c, 'w').write('__attribute__((aligned(16))) const unsigned char shader_%s[] = {%s};\nconst unsigned int '
                           'shader_%s_size = %d;\n' % (name, ','.join(map(str, d)), name, len(d)))
    return out


RELEASE = []    # --release: the translated code at -O2 (slow to compile, objects of its own), as the NFS port builds it
CHECK = []      # --check-alignment: aligned float accesses of the translated code report addresses that are not (include/recomp.h)
TRACE = []      # --trace: parts of generated files built to log their calls (src/port/functiontrace.cpp)


def job(src):
    traced = src.startswith('generated/') and any(t in src for t in TRACE)
    release = RELEASE and src.startswith('generated/') and not traced and src.count('.') > 1
    check = CHECK and src.startswith('generated/') and not traced and src.count('.') > 1 and '32a(' in open(src).read()
    name = src.replace('/', '__').rsplit('.', 1)[0]
    obj = 'build/obj/' + name + ('.trace.o' if traced else '.check.o' if check else '.O2.o' if release else '.o')
    counts = None; counted = src.endswith('.cpp') and not src.startswith('src/platform/pgo') and (not src.startswith('generated/') or src.count('.') > 1)
    if COUNT: obj = 'build/count/' + name + '.o'
    elif RELEASE and counted and not traced and not check and os.path.exists(PROFILE + name + '.gcda'): counts = PROFILE + name + '.gcda'
    if src.startswith(JPEG): cmd = [BIN + 'arm-vita-eabi-gcc', '-O3', '-w', '-I' + JPEG[:-1]] + COMMON
    elif src.endswith('.c'): cmd = [BIN + 'arm-vita-eabi-gcc', '-O2'] + COMMON
    elif src.startswith('generated/'):
        opt = list(GEN)
        if release and not check: opt[0] = '-O2'
        if check: opt += ['-DRC_CHECK_ALIGNMENT']
        if traced: opt += ['-finstrument-functions', '-finstrument-functions-exclude-file-list=include/,_inline.h']
        if src.count('.') == 1: opt[0] = '-O0'            # registration tables: run once, slow to optimise
        cmd = [BIN + 'arm-vita-eabi-g++'] + CXX + COMMON + opt
    else: cmd = [BIN + 'arm-vita-eabi-g++'] + CXX + COMMON + ['-O2', '-Wall', '-Wextra', '-fno-strict-aliasing', '-fno-tree-loop-distribute-patterns'] + GEN[3:]
    if src == 'src/port/main.cpp': cmd += ['-DNFSU_VERSION="%d.%d"' % VERSION]
    if COUNT and src.endswith('.cpp'): cmd += COUNTING if counted else COUNTING[4:]
    if counts: cmd += ['-fprofile-use=' + os.path.abspath(counts)] + COUNTED + (SHORT if release else [])
    cmd += ['-c', src, '-o', obj]; text = ' '.join(cmd[1:])
    if not stale(obj, src, text, counts): return src, obj, None
    r = subprocess.run(cmd, capture_output=True, text=True, env=ENV)
    if r.returncode and os.path.exists(obj): os.remove(obj)
    if not r.returncode: open(obj[:-2] + '.cmd', 'w').write(text)
    return src, obj, r


def run(*cmd):
    r = subprocess.run(list(cmd), capture_output=True, text=True, env=ENV)
    if r.returncode: sys.exit('%s\n%s' % (' '.join(cmd)[:200], (r.stdout + r.stderr)[-6000:]))
    return r.stdout + r.stderr


# The game's files in a folder like ux0:data/SuperChix76/, without what the port or the player wrote there (as ../scripts/to_vita.sh).
def game_files(folder):
    skip = ('sc76.log', 'sc76.cfg', 'input.txt', 'registry.txt')
    found = sorted(os.path.relpath(f, folder) for f in glob.glob(os.path.join(folder, '**', '*'), recursive=True) if os.path.isfile(f))
    found = [f for f in found if not f.startswith(('windows/', 'disc/')) and f not in skip and not os.path.basename(f).startswith('.')]
    if 'HotChix2.exe' not in found or not any(f.lower().endswith('.cue') for f in found):
        sys.exit('%s: HotChix2.exe or the .cue of the CD image is missing' % folder)
    return found


def main():
    p = argparse.ArgumentParser(); p.add_argument('--objects-only', action='store_true'); p.add_argument('--only')
    p.add_argument('-j', type=int, default=max(2, (os.cpu_count() or 4) - 2)); p.add_argument('--lines', type=int, default=12)
    p.add_argument('--trace', default='', help='parts of generated file names, comma separated')
    p.add_argument('--release', action='store_true', help='translated code at -O2')
    p.add_argument('--count', action='store_true', help='a build that counts branches, as build/count/eboot.bin (tests/train.sh)')
    p.add_argument('--check-alignment', action='store_true', help='report unaligned floats in the fast functions')
    p.add_argument('--game-files', default='', help='a folder with the game: also build/sc76_with_game.vpk, for the owner only')
    a = p.parse_args(); RELEASE[:] = [1] if a.release or a.count else []; COUNT[:] = [1] if a.count else []; os.makedirs('build/count', exist_ok=True)
    CHECK[:] = [1] if a.check_alignment else []; TRACE[:] = [t for t in a.trace.split(',') if t]; os.makedirs('build/obj', exist_ok=True); os.makedirs('tmp', exist_ok=True)
    src = [f for f in sorted(glob.glob('src/**/*.cpp', recursive=True)) + [c for c in sorted(glob.glob(JPEG + '**/*.c', recursive=True)) if os.path.basename(c) not in INCLUDED] + sorted(glob.glob('generated/*/*.cpp')) + shaders()
           if not f.startswith(SKIP) and (a.count or not f.startswith('src/platform/pgo')) and (not a.only or a.only in f)]
    objs, bad = [], 0
    with cf.ThreadPoolExecutor(a.j) as ex:
        for s, o, r in ex.map(job, src):
            objs.append(o)
            if r is None: continue
            if r.returncode:
                bad += 1; errs = [l for l in r.stderr.splitlines() if 'error' in l or 'undefined' in l]
                print('FAILED %s (%d errors)' % (s, len(errs))); print('\n'.join('   ' + l[:220] for l in errs[:a.lines]))
            elif 'warning' in r.stderr and s.startswith('src/port'): print(r.stderr[:1500])
    print('%d objects, %d failed' % (len(objs), bad))
    if bad: sys.exit(1)
    if a.objects_only or a.only: return
    out = 'build/count/' if a.count else 'build/'
    open('build/objects.txt', 'w').write('\n'.join(objs))
    run(BIN + 'arm-vita-eabi-g++', *ARCH, *(['-fprofile-generate'] if a.count else []), '-Wl,-q', '-Wl,-T,vita.ld', '-Wl,--gc-sections', '-Wl,--undefined=sceUserMainThreadStackSize',
        '-o', out + 'sc76.elf', '@build/objects.txt', *LIBS)
    run(BIN + 'vita-elf-create', out + 'sc76.elf', out + 'sc76.velf')
    run(BIN + 'vita-make-fself', '-c', '-s', out + 'sc76.velf', out + 'eboot.bin')
    if a.count: return print('built build/count/eboot.bin')
    run(BIN + 'vita-mksfoex', '-s', 'TITLE_ID=SCHIX0076', '-s', 'APP_VER=%02d.%02d' % VERSION, '-d', 'ATTRIBUTE2=12', "SuperChix '76",
        'build/param.sfo')
    root = next(r for r in ART if os.path.exists(r + 'icon0.png'))
    art = [a for f in sorted(glob.glob(root + '*.png') + glob.glob(root + 'livearea/**/*.*', recursive=True)) for a in ('-a', '%s=sce_sys/%s' % (f, f[len(root):]))]
    run(BIN + 'vita-pack-vpk', '-s', 'build/param.sfo', '-b', 'build/eboot.bin', *art, 'build/sc76.vpk')
    print(run(BIN + 'arm-vita-eabi-size', 'build/sc76.elf')); print('built build/sc76.vpk')
    if a.game_files:
        game = game_files(a.game_files)
        files = [x for f in game for x in ('-a', '%s=SuperChix76/%s' % (os.path.join(a.game_files, f), f))]
        run(BIN + 'vita-pack-vpk', '-s', 'build/param.sfo', '-b', 'build/eboot.bin', *art, *files, 'build/sc76_with_game.vpk')
        print('built build/sc76_with_game.vpk with %d game files from %s: only for the owner\'s own Vita' % (len(game), a.game_files))


if __name__ == '__main__':
    main()
