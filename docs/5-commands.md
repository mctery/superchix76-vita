# Commands, tools and notes

## Commands

From the main folder:

```zsh
./play-vita.command            # play the port in Vita3K
scripts/handover.sh            # install the latest build in emu/ and reset it. Add "port/build/eboot.bin keep" to keep the saves
wine/play-cd.command           # play the original CD edition in Wine
```

From `port/`:

```zsh
../tools/venv/bin/python build.py --release -j 8    # compile what has changed, about 10 seconds, or 3 minutes for everything
tests/regen.sh                                      # translate the game again and compile. Output in tmp/build.out
../scripts/testemu.sh                               # make the test emulators emu2 and emu3. Needed for everything below
./play.sh <name> 100 < tests/input/rec0s.txt        # run a test script. Pictures in tmp/shots/, log in tmp/<name>.log
tests/ab.sh tests/input/rec0s.txt <name>            # compare translated and NEON code frame by frame. Prints only differences
tests/tracks.sh <name> 0 2 4 7                      # the same on four tracks, with the time of a heavy frame. About 6 minutes
tests/easy.sh on                                    # test data for emu2: slow rivals, one lap, all unlocked. "off" restores the game's own
tests/allsnaps.sh                                   # snapshots before loading the menu and four tracks. Repeat after each compile
tests/lall.sh menu load0 load2 load4 load7          # replay the loading from the snapshots: time and memory comparison
../tools/venv/bin/python -I ../scripts/replay.py tmp/<name>.snap build/sc76.elf --top 40    # time per function of one frame
```

From the main folder, for analysis:

```zsh
tools/venv/bin/python -I scripts/fn.py analysis/decomp/hotchix2.c 00460470                  # C code of a function
tools/venv/bin/python scripts/x86dis.py original/game/_dir0/HotChix2.exe 0x460470 0x460960  # machine code of a function
python3 -I scripts/pe.py original/game/_dir0/HotChix2.exe                                   # imports and exports
python3 -I scripts/codemap.py original/game/_dir0/HotChix2.exe analysis/hotchix2_functions.json
tools/venv/bin/python scripts/loadtime.py port/tmp/load0.snap port/build/sc76.elf \
  --data emu2/portable/fs/ux0/data/SuperChix76 --top 60                                     # time per function while loading a track
```

`replay.py` also takes `--translated` and `--alignment`. `loadtime.py` takes `--alignment`, `--tree 4102c0`, and `--until 5` for the menu.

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

## Notes

- `HotChix2.exe` finds drawing functions by the names that `did3d.dll` exports. `Driver=d3d` in `hcgs.ini` probably selects the library. This is not confirmed.
- Wine 11.23 under Rosetta sometimes crashes when the game starts. `WINEDEBUG=+seh,+loaddll` makes it more stable, and `play-cd.command` sets it. If it still crashes, start it again. Do not use `+snoop` or `+relay`.
- `wine/prefix/drive_c/SuperChix-CD` has music turned off (`MusicStatus=0`), because only the data track is mounted there. It uses the `d5use.dll` from November 2000 (`D5use.dll.file29`), which is closest to the game's build.
- The installer contains libraries whose names differ only in upper and lower case. `iscab6.py` adds `.fileNN` to the duplicates.
- The source in git is the source of build 2. This was confirmed on 20 Dec 2026 with a fresh clone. A build from scratch has a different hash for two reasons: 36 files of build 2 were compiled before two compiler flags were added, and `d5use` and `d5usex` were translated before the last change to the recompiler. Both play the same, compared over 1,248 race frames. `build.py` now compiles a file again when its flags change.
