# Tests and speed

The port uses the full CD edition, with every track, every car and the CD music. All tests here ran in Vita3K on 20 and 21 Dec 2026, driven by scripts. What was measured on a real Vita is in [Results on the Vita](4-on-the-vita.md).

## Version 0.5, test build 1

Tested on 21 Dec 2026 in Vita3K (`emu2`, `emu3`), played on a Vita on 22 Dec 2026 ([results](4-on-the-vita.md#version-05-test-build-1)). Installer in `releases/0.5-test1/`, without the game.

| Test | Result |
|---|---|
| The needle of the speedometer, its four corners as drawn (`dump` in a script) at three speeds | A rectangle at every angle (90.00 degrees at the corners), width to length 0.2808 as in its picture (0.2797), the hub on the same point of the display (860.0, 444.7) at all three. With version 0.4 the hub was an oval that leaned with the needle (pictures in `port/tmp/meter/`, not in git) |
| A race recorded with version 0.4 (`tests/one.sh tests/input/rec0s.txt`, reference made with the eboot of release `v0.4`) | Clock, cars, draws, indices and calls the same in all 1,248 pictures. Only the mean of the vertices differs, in race pictures: the needle |
| The same with the watchdog | The same as without it, picture for picture. No watchdog line |
| England, level 4, the car driven into walls nine times (`tmp/crash4.txt`), as before the hang of version 0.4 | No hang, no watchdog line. The music of the track started again twice, as on the Vita |
| The watchdog, with the game's thread held 4 s in a loop and 4 s in a wait for a semaphore (a temporary change, taken out again) | After 3 s it wrote the state of both threads: running on core 0; waiting (type 0x20) for "test stall". The helper waited for "drawing", the shared work was done (518 of 518 draws), and the car's values were read. Vita3K does not count the run time of a thread, so "ran 0 us" there |
| Built again from the source in git on 22 Dec 2026, before the release | `eboot.bin` and `sc76.elf` the same, byte for byte, as in the installer played on the Vita |

## Version 0.4, test build 1

Tested on 21 Dec 2026, in Vita3K (`emu6`) and on the Mac. Not played on a Vita yet. Installer in `releases/0.4-test1/`, without the game.

| Test | Result |
|---|---|
| Install code compiled for the Mac, from the `.cue` and `.bin` and from `disc.iso` | The 1,166 files are the same as in `emu/`, byte for byte, 0.5 s |
| The same, run again; with `HotChix2.exe` removed, `menu.bin` damaged and `hcgs.ini` changed | Nothing written; 2 files written and `hcgs.ini` kept |
| An image cut at 8 MB, and one with a byte changed in `data2.cab` | Stops at the first file that does not match, `HotChix2.exe` not written |
| Vita3K, data folder with only the `.cue` and `.bin` | Progress on the screen, 1,166 files in 1.8 to 2.2 s, then the menu and a race on Amazon. The files equal those of `emu/` |
| Vita3K, a cut `disc.iso`, and no image at all | The message that the install failed, and the message to copy the CD image |

## Version 0.3, so far

Tested on 21 Dec 2026 in Vita3K. Test builds 1 to 4 were played on a Vita the same day ([results](4-on-the-vita.md#version-03-test-build-4)).

| Test | Result |
|---|---|
| Races on Desert and Amazon, translated against rewritten functions and against version 0.2, 2,510 pictures, after each group of new functions up to test build 3 | Identical in every picture, apart from nine pictures of the hidden camera flight that differed in version 0.2 already |
| Memory addresses that a Vita refuses, in the rewritten functions, on all four tracks and Cop Chase | None |
| A race to the finish, the standings and the way back to the menu, the pause menu, the PS button | Passed at 60 fps |
| Race at 60 fps, emulator alone | 0 or 1 delayed pictures in ten seconds, from button press to picture 32 ms. Test build 2: 41 ms |
| Test builds 2 and 3: PS button during a race and back | The race time goes on where it was. In the emulator the display caught up 4 times afterwards |
| Test build 4: photographs of 3, 2, 1, go!, of the brake lights, and of the loading pictures at the start, before a race, after the finish and after leaving a race | "go!" grows as one word to the ends of the display, the brake lights shine on the lamps, the loading picture is as high as the display with white beside it and nothing of an older one |
| Test build 4: the first page after leaving a race | Without "Exit", as at the start |
| Test build 4: races on Amazon and Desert against test build 3 | Identical in every picture |
| Test build 5: the log of each time the rhythm gives way, with `use_core3=off` | The lines are there, helpers, sound and files on core 2. The race on Amazon is identical to test build 4 in every picture |
| Test build 6: the installer with the game and an empty `ux0:data/SuperChix76/` | Menu, CD music, race and the way back to the menu work. The data folder gets only what the port and the game write: `hcgs.ini`, `registry.txt`, `data/menu/menu.bin`, `windows/`, the files copied off the CD |
| Test build 6: the race on Amazon, with the game in the data folder and with it only in the installer | Identical to test build 5 in every picture, both ways |

When the emulator shares the computer with another test, or after the PS button, its GPU does not keep up with 60 pictures a second, and many pictures are late. At 40 fps the same test has none. This is the emulator: the GPU of the Vita needs 5 to 9 ms for a picture.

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

Time in milliseconds for one heavy picture at 444 MHz, with eight cars a few seconds after the start. At 40 fps a picture may take 25 ms, at 60 fps 16.7 ms.

| Track | Version 0.1, one core | Version 0.2, core of the game | Version 0.2, helper | Version 0.3, core of the game | Version 0.3, helper |
|---|---|---|---|---|---|
| Amazon | 30.5 | 16.1 | 6.4 | 13.6 | 6.3 |
| Amazon backward, the heaviest picture of a minute | 27.2 | 16.7 | 7.2 | Not measured | |
| Desert | 28.6 | 17.6 | 3.8 | 14.4 | 3.8 |
| England | 24.2 | 13.6 | 4.0 | 11.6 | 4.0 |
| San Francisco | 26.0 | 16.0 | 3.7 | 13.7 | 3.7 |
| Cop Chase | 25.0 | 13.6 | 5.1 | 11.7 | 5.1 |

These figures were not measured on a Vita. The instructions of one picture are replayed in Unicorn and timed with a model of the Cortex-A9 and its instruction cache (`scripts/loadtime.py --frame`). For version 0.1 the real Vita took about 1.07 times as long as the model says.

The rest of the work on the core of the game is spread widely: physics and rivals take about 8 ms of the heaviest picture, going through the scene 5 ms, reflections 1 ms. No single function there takes more than 1.1 ms. In version 0.3 the largest are the reflections (`0x494f70`, native, 0.7 ms), the tyre forces (`0x4463b0`, 0.4 ms) and noting the meshes (0.4 ms). The model leaves out the data cache: the helper takes about 1.5 times as long on the Vita as in the model.

Each of the functions in `NATIVE` (`generate_sc76.py`) gives the same result as the translated code. 16 of them are used for drawing and the scene, 13 for loading and 1 for the clock. With `translated=1` in `sc76.cfg` the game runs the translated versions, which helps to find out whether a fault comes from the new code.

To rewrite another function, add its address to `NATIVE`, write `void sub_xxxxxx(App* app, CPU& cpu)` in the namespace `sc76::native`, run `tests/regen.sh` and compare with `tests/ab.sh`.

## Pitfalls with NEON

- GCC turns NEON float comparisons into scalar code. Use `less` and `notMore` from `neon.h`.
- Vita3K does not know the instruction `VSUBHN`, so pictures are garbled in the emulator although a Vita handles them. If graphics are wrong only in the emulator, look for `Undefined instruction` in `emu2/portable/run.log`. The bundled libjpeg-turbo avoids it in `neon-compat.h`.
- Vita3K does not report unaligned addresses, but a Vita crashes on them. Before every release run `tests/nativealign.sh 0 2 4 7 c` for the NEON code, and `loadtime.py --alignment` if the loading code has changed. For translated code, compile with `build.py --release --check-alignment` and run `tests/aligncheck.sh` with that build on the four tracks and with `champ3.txt` and `copend.txt`. In the translated code only the functions in `aligned.txt` can have this fault.
