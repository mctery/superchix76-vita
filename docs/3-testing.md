# Tests and speed

The port uses the full CD edition, with every track, every car and the CD music. All tests here ran in Vita3K on 20 Dec 2026, driven by scripts. What was measured on a real Vita is in [Results on the Vita](4-on-the-vita.md).

## Version 0.2

| Test | Result |
|---|---|
| One race on Amazon against the plain translated code, 1,306 pictures. Compared are all vertices, colours and textures, the number of draws and the positions of the cars | Identical in every picture |
| Races of 15 to 60 seconds on all four tracks against the code before the helper, 8,200 pictures | Identical |
| The same with the helper working as late as it can (`late=1`), which shows data that the game changes too early | Identical, no warnings |
| A race to the finish, the standings and the way back to the menu | Passed, 40 fps in all parts |
| The third championship, three races with the menus between them, and Cop Chase to the finish with a restart | Passed, with slow rivals and one lap per race |
| Options page: every line with Cross, left, right and touch | Passed |
| Circle pressed quickly or held on every page, also while the menu opens | The game never ends. This test found a way out in the first half second of the menu, which is closed now |
| Pause menu: Circle continues the race, "exit" leads to the main menu | Passed |
| PS button during a race and back, and the whole emulator halted for 8 seconds | The race goes on where it was, and the race time does not jump |
| Memory addresses that a real Vita refuses and an emulator accepts: all races above and the menus | Three functions read numbers from files at odd addresses and would have ended the game at the start. Corrected, none left |
| Time from button press to a new picture, with the display | 44 ms on average |

In the emulator a race runs at 40 fps with 0 to 2 delayed pictures in ten seconds.

## Version 0.1

These tests were not repeated in full with version 0.2, because the code they are about has not changed.

| Test | Result |
|---|---|
| All nine championship races up to "You are the Super Chix of '76!" | Passed, with slow rivals and one lap per race |
| Third championship, buttons only | Passed, same test data |
| Two full laps against normal rivals, Frisco backward | Passed |
| The other eight races for 15 seconds to 1 minute each | Passed |
| Missing files, no disc, saving | Passed |
| Six times from menu to race and back, and a hurried player with a slow card (8 ms added per file) | Passed |
| Every picture of a race against the plain translated code, four tracks, about 1,200 pictures each | Identical |

## Things that look odd but are intended

- "Visit website" in the menu does nothing.
- The original shows about 60 frames of a camera flying along the track before the start lights. The port runs this without showing it, which takes 0.1 to 0.2 seconds. The game uses the flight to upload textures and to calculate the light on every object, so removing it would move that work into the race. The 860 race frames that follow are the same either way. `track_survey=1` in `sc76.cfg` shows it again. In the code, state 0xd entered from 0xb calls `0x417a30`, then `0x496090`, which draws with flag 7. The value 4 in that flag shows the frame.
- The odd numbers that used to flash up before a race (LAP 5, PLACE 4) came from that flight.
- The player's picture flickers on the Overall Standings page. The original does the same.
- There is no mouse pointer. The D-pad moves from button to button.
- The two texts "SFX Sound" and "Engine Sound" on the Options page have the same object name in the game, `CAR_ENG_TITLE_BTN`.

## Speed

Time in milliseconds for one heavy picture at 444 MHz, with eight cars a few seconds after the start. At 40 fps a picture may take 25 ms.

| Track | Version 0.1, one core | Version 0.2, core of the game | Version 0.2, helper |
|---|---|---|---|
| Amazon | 30.5 | 16.1 | 6.4 |
| Amazon backward, the heaviest picture of a minute | 27.2 | 16.7 | 7.2 |
| Desert | 28.6 | 17.6 | 3.8 |
| England | 24.2 | 13.6 | 4.0 |
| San Francisco | 26.0 | 16.0 | 3.7 |
| Cop Chase | 25.0 | 13.6 | 5.1 |

These figures were not measured on a Vita. The instructions of one picture are replayed in Unicorn and timed with a model of the Cortex-A9 and its instruction cache (`scripts/loadtime.py --frame`). For version 0.1 the real Vita took about 1.07 times as long as the model says.

The rest of the work on the core of the game is spread widely: physics and rivals take about 8 ms of the heaviest picture, going through the scene 5 ms, reflections 1 ms. No single function there takes more than 1.1 ms.

Each of the functions in `NATIVE` (`generate_sc76.py`) gives the same result as the translated code. 16 of them are used for drawing and the scene, 13 for loading and 1 for the clock. With `translated=1` in `sc76.cfg` the game runs the translated versions, which helps to find out whether a fault comes from the new code.

To rewrite another function, add its address to `NATIVE`, write `void sub_xxxxxx(App* app, CPU& cpu)` in the namespace `sc76::native`, run `tests/regen.sh` and compare with `tests/ab.sh`.

## Pitfalls with NEON

- GCC turns NEON float comparisons into scalar code. Use `less` and `notMore` from `neon.h`.
- Vita3K does not know the instruction `VSUBHN`, so pictures are garbled in the emulator although a Vita handles them. If graphics are wrong only in the emulator, look for `Undefined instruction` in `emu2/portable/run.log`. The bundled libjpeg-turbo avoids it in `neon-compat.h`.
- Vita3K does not report unaligned addresses, but a Vita crashes on them. Before every release run `tests/nativealign.sh 0 2 4 7 c` for the NEON code, and `loadtime.py --alignment` if the loading code has changed. For translated code, compile with `build.py --release --check-alignment` and run `tests/aligncheck.sh` with that build on the four tracks and with `champ3.txt` and `copend.txt`. In the translated code only the functions in `aligned.txt` can have this fault.
