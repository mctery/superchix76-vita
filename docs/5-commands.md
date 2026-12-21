# Commands, tools and notes

## Build

You need [VitaSDK](https://vitasdk.org) in `tools/vitasdk/`, a Python environment in `tools/venv/` (`pip install -r port/recompiler/requirements.txt unicorn numpy Pillow`), and the CD edition's files in `original/game/_dir0/`.

```zsh
cd port
for m in d5use d5usex disw8r sc76; do
  ../tools/venv/bin/python generate_sc76.py --module $m --game ../original/game/_dir0 --out generated/$m
done
../tools/venv/bin/python build.py --release -j 8
```

This takes about five minutes and writes `build/sc76.vpk`. For the same speed as the released installer, count branches first ([Commands](#commands)). Without a `livearea/` folder, which `scripts/livearea.py` makes from the game's own pictures, the installer gets the plain icons in `port/assets/`.

`build/sc76.vpk` never contains game files. With `--game-files <folder>` (a folder laid out like `ux0:data/SuperChix76/`, with the CD image) `build.py` also writes `build/sc76_with_game.vpk`, which installs the game with the port: one installer of about 200 MB instead of the files in `ux0:data/`. It contains the game, so it is only for the owner's own Vita and is never published or given to anyone. Files in `ux0:data/SuperChix76/` still come first, and saves and settings are written there.

## Commands

From the main folder:

```zsh
./play-vita.command            # play the port in Vita3K
scripts/handover.sh            # install the latest build in emu/ and reset it. Add "port/build/eboot.bin keep" to keep the saves
wine/play-cd.command           # play the original CD edition in Wine
```

From `port/`:

```zsh
../tools/venv/bin/python build.py --release -j 8    # compile what has changed: 5 to 60 seconds, or about 5 minutes for everything
tests/regen.sh                                      # translate the game again and compile. Output in tmp/build.out
../scripts/testemu.sh                               # make the test emulators emu2 and emu3. Needed for everything below
./play.sh <name> 100 < tests/input/rec0s.txt        # run a test script. Pictures in tmp/shots/, log in tmp/<name>.log
tests/photos.sh <script> <folder>                   # the same, with lossless pictures of 960x544
tests/easy.sh on                                    # test data for emu2: slow rivals, one lap, all unlocked. "off" restores the game's own
```

The pictures in `docs/images/` were taken on 22 Dec 2026 with `tests/photos.sh` and version 0.5: one script per track (`level 0`, `2`, `4`, `7`, and Cop Chase through the menu), with `drive on` and a `shot` every few seconds, the best one of each track saved as JPEG.

To compare two builds, or to look for faults:

```zsh
tests/rec.sh emu2 <eboot.bin> tests/input/rec0s.txt <name>       # record every picture of a race
../tools/venv/bin/python -I ../scripts/compare.py tmp/<a>.bin tmp/<b>.bin   # where two records differ
tests/rec.sh emu3 <eboot.bin> tests/input/rec0s.txt <name> "late=1"         # the helper works as late as it can. Faults are in the log
tests/ab.sh tests/input/rec0s.txt <name>            # translated against rewritten functions, picture by picture. Prints only differences
tests/home.sh ps                                    # leave a race with the PS button and come back. "stop" halts the whole emulator
tests/nativealign.sh 0 2 4 7                        # addresses that a Vita would refuse, rewritten functions
tests/aligncheck.sh <eboot.bin> 0 2 4 7             # the same for the translated code, with a build made with --check-alignment
```

To measure:

```zsh
tests/frames.sh <name>                              # processor time of a heavy picture of four tracks and Cop Chase. About 2 minutes
tests/heavy.sh 1                                    # the pictures of a race that take the longest
tests/snapat.sh emu2 <name> <script> <picture>      # processor time of one picture of a recorded race
tests/allsnaps.sh                                   # snapshots before loading the menu and four tracks. Repeat after each compile
tests/lall.sh menu load0 load2 load4 load7          # replay the loading from the snapshots: time and memory comparison
```

To count branches again after larger changes to the code (see [How the port works](2-port.md#how-the-code-became-faster)):

```zsh
../tools/venv/bin/python build.py --count -j 8      # a build that counts, about 6 minutes
tests/train.sh 0 2 4 7                              # runs it on four tracks, about 1 minute
../tools/venv/bin/python build.py --release -j 8
```

Without counts in `build/profile/` the build works the same, but is slower on the Vita.

From the main folder, for analysis:

```zsh
tools/venv/bin/python -I scripts/fn.py analysis/decomp/hotchix2.c 00460470                  # C code of a function
tools/venv/bin/python scripts/x86dis.py original/game/_dir0/HotChix2.exe 0x460470 0x460960  # machine code of a function
python3 -I scripts/pe.py original/game/_dir0/HotChix2.exe                                   # imports and exports
python3 -I scripts/codemap.py original/game/_dir0/HotChix2.exe analysis/hotchix2_functions.json
tools/venv/bin/python scripts/loadtime.py port/tmp/load0.snap port/build/sc76.elf \
  --data emu2/portable/fs/ux0/data/SuperChix76 --top 60                                     # time per function while loading a track
```

`loadtime.py` takes `--frame` for one picture, `--whole` to go on to the begin of the next one, `--alignment`, `--tree 4102c0`, and `--until 5` for the menu. `replay.py` is the older tool for one picture: it runs only the game's thread and takes `--translated` and `--alignment`.

## Tools

| Tool | Version | Location |
|---|---|---|
| [Vita3K](https://github.com/Vita3K/Vita3K) | 0.2.1 build 4696 (arm64) | `emu/`, with its data in `portable/`. No firmware installed, the port does not need it |
| [VitaSDK](https://github.com/vitasdk/autobuilds) | Snapshot 2026-12-16, GCC 15.2.0 | `tools/vitasdk/` |
| [Wine](https://github.com/Gcenx/macOS_Wine_builds) | 11.23 devel, through Rosetta | `wine/`. `run.sh` starts it in a sandbox (`game.sb`) without network |
| capstone, unicorn, numpy, Pillow | From pip | `tools/venv/` |
| [Ghidra](https://github.com/NationalSecurityAgency/ghidra) and a JDK | 12.2 and 25 | Deleted to save space. To decompile again, run `tools/dl/get.sh`, then `tools/decompile.sh` |
| REA and rizin | 7.2.0 and 0.9.1 | Installed on the Mac |
| [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) | 2.1.5.1 (BSD and IJG) | `port/src/third_party/jpeg/`, decoder only. Archive SHA-256 `61846251941e5791005fb7face196eec24541fce04f12570c308557529e92c75` |
| UG1VITA recompiler and runtime | 1.0.2 (MIT) | `port/recompiler/`, `port/include/`, `port/src/lib/`. Five MMX instructions were added |

## Folders

| Folder | Contents | In git |
|---|---|---|
| `port/` | The port: `src/`, `include/`, `recompiler/`, `shaders/`, `tests/` | Yes |
| `port/generated/`, `port/build/`, `port/tmp/` | Translated code, compiled files, test results | No |
| `docs/` | Documents, and the pictures of README.md in `docs/images/` | Yes |
| `scripts/` | Tools for analysis, measuring and installing | Yes |
| `analysis/` | Code map and logs from the Vita | Partly |
| `analysis/decomp/` | Game code decompiled to C | No |
| `original/` | `archives/` zip files, `image/` CD image, `disc/` files on the CD, `game/` installed game, `rip/` online edition | No |
| `livearea/` | Icon and LiveArea pictures made from game artwork | No |
| `releases/` | Finished builds and the test builds since version 0.3. `0.3-test6/SuperChix76_with_game.vpk` contains the game: only for the owner | No |
| `emu/` | Vita3K for playing on the Mac. Tests run in copies made by `scripts/testemu.sh` | No |
| `wine/` | Wine for running the original game, started with `play-cd.command` | Scripts only |
| `tools/` | VitaSDK, Python environment, decompiler scripts | Scripts only |
| `test-app/` | Small program that checks VitaSDK | Yes |
| `psvitaalive/` | Entry for the PSVitaAlive store, with its icon and pictures | Yes |

To play on the Mac, double-click `play-vita.command`.

## Notes

- `HotChix2.exe` finds drawing functions by the names that `did3d.dll` exports. `Driver=d3d` in `hcgs.ini` probably selects the library. This is not confirmed.
- Wine 11.23 under Rosetta sometimes crashes when the game starts. `WINEDEBUG=+seh,+loaddll` makes it more stable, and `play-cd.command` sets it. If it still crashes, start it again. Do not use `+snoop` or `+relay`.
- `wine/prefix/drive_c/SuperChix-CD` has music turned off (`MusicStatus=0`), because only the data track is mounted there. It uses the `d5use.dll` from November 2000 (`D5use.dll.file29`), which is closest to the game's build.
- The installer contains libraries whose names differ only in upper and lower case. `iscab6.py` adds `.fileNN` to the duplicates. The port uses `D5use.dll` (file 29), not `d5use.dll`.
- `tools/venv/bin/python -I scripts/install_list.py original/disc/apps <game folder> port/src/port/install_files.h` makes the list the port installs from. Run it again only if the files the port needs change.
- The source of version 0.1 (build 2) is the commit `7f55159`. This was confirmed on 20 Dec 2026 with a fresh clone. A build from scratch has a different hash, because 36 files of build 2 were compiled before two compiler flags were added, and two libraries were translated before the last change to the recompiler. Both play the same.
- `build.py` compiles a file again when its source, a header, its flags or its counts change.
