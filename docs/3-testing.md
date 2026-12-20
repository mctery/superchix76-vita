# Tests and speed

## Test results

The port uses the full CD edition, with every track, every car and the CD music.

Tests ran in Vita3K on 20 Dec 2026, driven by scripts. Build 1 is the first one that was installed on the Vita. Build 2 loads faster and is the one installed now.

| Test | Result |
|---|---|
| All nine championship races up to "You are the Super Chix of '76!" | Passed before build 1, with slow rivals and one lap per race |
| Third championship, buttons only | Passed with builds 1 and 2, same test data |
| Two full laps against normal rivals, Frisco backward | Passed with build 1 |
| The other eight races for 15 seconds to 1 minute each, and the pause menu | Passed with build 1 |
| Cop Chase for two laps, then a restart from its menu | Passed with build 1. With build 2 only loading and the first part were run |
| All options, saving, all resolutions, touch, missing files, no disc | Passed before build 1. With build 2 only the options were repeated |
| Six times from menu to race and back, and a hurried player with a slow card (8 ms added per file) | Passed with build 2 |
| Every frame of a race against the plain translated code, four tracks, about 1,200 frames each | Identical with build 2 |
| Memory addresses that a real Vita refuses and an emulator accepts | None found in four tracks. Build 2 was also checked while loading the menu and four tracks |
| Time from button press to a new frame, without the display | 16 to 26 ms on average in a race. Some frames took longer when the Mac was busy. The log line is `input to picture` |

Still open: England, Frisco and Cop Chase on the real Vita.

## Things that look odd but are intended

- "Visit website" in the menu does nothing.
- The original shows about 60 frames of a camera flying along the track before the start lights. Build 2 runs this without showing it, which takes 0.1 to 0.2 seconds. The game uses the flight to upload textures and to calculate the light on every object, so removing it would move that work into the race. The 860 race frames that follow are the same either way. `track_survey=1` in `sc76.cfg` shows it again. In the code, state 0xd entered from 0xb calls `0x417a30`, then `0x496090`, which draws with flag 7. The value 4 in that flag shows the frame.
- The odd numbers that used to flash up before a race (LAP 5, PLACE 4) came from that flight and are gone in build 2.
- The player's picture flickers on the Overall Standings page. The original does the same.
- There is no mouse pointer. The D-pad moves from button to button.

## Speed

CPU time for one heavy frame, with eight cars at the start, calculated at 444 MHz:

| Track | Translated code | Now |
|---|---|---|
| Amazon | 42.6 ms | 20.7 ms |
| Desert | 33.9 ms | 19.3 ms |
| England | 33.0 ms | 15.5 ms |
| Frisco | 46.6 ms | 17.8 ms |

These figures were not measured on a Vita. The instructions of one frame are replayed in Unicorn and timed with a simple Cortex-A9 model that assumes all data is in the cache. The real Vita is about 1.3 times slower: the heavy part of Amazon took 27.9 ms.

The gain comes from 24 functions rewritten with NEON. Another 13 are used for loading. All 37 are listed in `NATIVE` in `generate_sc76.py`. Each one gives the same vertices and colours as the translated code on four tracks, 1,200 to 1,300 frames each. With `translated=1` in `sc76.cfg` the game runs the translated versions, which helps to find out whether a graphics fault comes from the new code.

To rewrite another function, add its address to `NATIVE`, write `void sub_xxxxxx(App* app, CPU& cpu)` in the namespace `sc76::native`, run `tests/regen.sh` and compare with `tests/tracks.sh`.

The most expensive parts that are left: `closeDraw` in `did3d.cpp`, `0x458c90` and `0x4590d0` (coordinates), `0x4463b0` (tyres), `0x443a50`, `0x42f3b0` and `0x441710`.

## Pitfalls with NEON

- GCC turns NEON float comparisons into scalar code. Use `less` and `notMore` from `neon.h`.
- Vita3K does not know the instruction `VSUBHN`, so pictures are garbled in the emulator although a Vita handles them. If graphics are wrong only in the emulator, look for `Undefined instruction` in `emu2/portable/run.log`. The bundled libjpeg-turbo avoids it in `neon-compat.h`.
- Vita3K does not report unaligned addresses, but a Vita crashes on them. After changing NEON code run `tests/nativealign.sh 0 2 4 7`, and `loadtime.py --alignment` for the loading code. For translated code, compile with `build.py --release --check-alignment` and run `tests/aligncheck.sh`.
