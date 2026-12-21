# How the port works

The x86 code is translated to C++ ahead of time (static recompilation), the same way the NFS Underground port does it. The recompiler and the Win32 runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) 1.0.2 (MIT). Its source is outside this repository in `../vita/nfs/source/ug1/`. A Vita version of `did3d.dll` was written from scratch, so DirectX 6 does not have to be recreated.

- Four files are translated without patches: `HotChix2.exe`, `d5use.dll`, `d5usex.dll` and `disw8R.dll`.
- The disc check is translated with the rest and works as it did. Drive D: reads your own disc image. Do not replace `D5AppIsLocked` with a function that always passes.
- One value in memory is changed: the resolution table at `0x4bc158` offers 960x544 instead of 1024x768, so races have the size of the display.

## What differs from the original

| Subject | Original | Port |
|---|---|---|
| Frame rate | Up to 50 fps in a race, at uneven intervals | 60 fps at even intervals, in races and menus (version 0.2: 40) |
| Picture size | Chosen on the Options page | Races are drawn at 960x544. Menus and loading pictures are made for 4:3. They fill the height of the display, and their background goes on to the left and right |
| Instruments in a race | Stretched with the picture | Keep their 4:3 proportions and stay at the side they belong to |
| Options page | Eight settings | Voices, SFX Sound, Engine Sound and Music. The others are fixed: joystick, highest detail, 960x544 |
| Leaving the game | "Exit" on the first page, or the back button | The PS button. "Exit" is gone, and Circle does nothing on the first page |
| Saving | When the player leaves through "Exit" | As soon as something changes |
| Camera flight before the start | Shown | Runs without being shown |

Nothing of the picture is left out. The vertices, colours and textures are the same as in the original, compared picture by picture.

Two layers over a race are no instruments: the game draws them with the camera of the race, as the track. These are the flares on the lamps of the cars, and 3, 2, 1, go! before the start, which fly in front of the camera. They keep the place and the proportions the camera gives them. Up to test build 3 of version 0.3 they were handled as instruments: the brake lights shone beside the lamps, nearer the middle of the car, the figures were too narrow, and the letters of "go!" moved apart as the word grew.

The needle of the speedometer is the one instrument that turns. In the 960x544 mode the game draws the instruments 1.32 times too wide: it makes the needle 1.5 times as wide and 1.13 times as long as at 640x480, then turns it. The port then narrows the instruments at the left and right by 0.756, which is right for what stands upright but sheared the needle when it leaned. Its red hub became an oval that leaned with it, and the needle pointed a few degrees beside the speed. Since version 0.5 the port gives the needle its 640x480 width across its own length, around the hub, which stays where it was (`straightenNeedle` in `did3d.cpp`). The needle is then a rectangle at every angle, as at 640x480.

A loading picture is a page of 640x480. Before a race the game puts it in the middle of the 960x544 mode at its own size. After a race it does the same, changes to 640x480 and lays a second page over the first. The port shows the page as high as the display in both modes, only what lies on it, as the screen of the original did, and beside it the colour of its left and right end. Up to test build 3 the page before a race was small, and after a race part of the first page showed beside the second.

## Controls

| Vita | Menu | Race |
|---|---|---|
| D-pad, left stick | Move between buttons | Steer |
| Cross, R | Select (Cross) | Accelerate |
| Square, L | | Brake, reverse |
| Circle | Back | Handbrake |
| Triangle | | Change camera |
| Start | Next, start the race | Pause |
| Select | | Horn |
| PS button | Leave the game. Progress is already saved | The same. The race goes on when you return |

On the Options page, up and down choose one of the four sounds, and Cross, left or right turns it on or off. Menu buttons can also be touched. All other settings are fixed. The keyboard layout for playing on a Mac is printed by `play-vita.command`.

## How a picture is made

The game was written for one processor core. The work is now shared like this:

| Core | Work |
|---|---|
| 0 | The game: physics, rivals, and what is in view. For each part of a mesh it only writes down where its data is, which lamps shine on it and how it is placed (`fastmesh.cpp`) |
| 1 | The helper: light, coordinates and clipping of these parts, sorting, and the data for the GPU (`did3d.cpp`). Then the render thread, which starts the GPU |
| 2 | Sound, files, and part of the command lists for the GPU |
| 3 | The same as core 2, only with CapUnlocker |

The helper starts as soon as the first parts are noted. When the game has to wait for it, the game's thread takes over the work that is left. The helper is always done before the game changes data that it reads: when the next picture begins, before memory is freed, when the camera changes, and before the windows of the cars get new coordinates.

## The rhythm of the pictures

The display of the Vita shows 59.94 pictures a second. Since version 0.3 the port makes a picture for every period (`pace.cpp`). Three things keep the movement even:

1. Every picture begins one period after the one before. The buttons are read then.
2. The moment at which it appears is fixed when it begins, two and a half periods later. A picture that takes longer than 16.7 ms can still be on time, and the GPU needs 7 to 10 ms after the game.
3. The game's clock goes on by the time between two appearances, not by the time it took to calculate them. The cars move exactly as far as the display shows.

Only when the game is more than 10 ms behind does the rhythm move on by a whole period. The log counts this as `delayed`. A picture that misses its moment appears one period later, and so do the ones after it until the rhythm moves on, still one period apart but 17 ms later. The log counts these as `late`, and the pictures that stayed on the display longer than planned as `repeated`. Only `delayed` and `repeated` can be seen.

The first test build of version 0.3 used two periods and 7 ms. On the Vita its pictures were late for most of a race, after one slow picture in the first minute: 50 ms from button to picture instead of 33. Two and a half periods give a steady 42 ms. When pictures are still late for half a second while the game is in time, the game leaves out one begin: the pictures on their way fill the gap, nothing can be seen of it, and the game's clock does not count the period. The log counts this as `caught up`. Three display buffers are enough for two and a half periods: the GPU draws a picture into the buffer of the one three before, which has left the display half a period after the begin. `rhythm=40` in `sc76.cfg` gives the rhythm of version 0.2 for tests: a picture every one and a half periods, shown for one and for two periods in turn.

50 fps, the limit of the original, does not divide into 60. Pictures were shown for one or two periods in an irregular order, which looks like stutter even when the average is high.

### 60 fps

At 60 fps a picture may take 16.7 ms on the game's thread, and the helper has the same time on core 3, or on core 2 with the sound if CapUnlocker is not installed. The render thread is on core 1.

The game calculates the cars in steps of 10 ms, 100 a second at any frame rate: `0x42ef60` calls `0x42f2f0` with 0.01 once for each whole step that has passed. At 60 fps a picture holds one or two steps, and the heaviest pictures have two, as in the [speed model](3-testing.md#speed), whose clock goes on by 20 ms per picture. Rivals, the scene and the reflections are calculated once per picture, so they cost 1.5 times as much per second as at 40 fps.

Version 0.2 needed up to 17.6 ms in the model for the heaviest picture, about 19 ms on the Vita. Version 0.3 needs up to 14.9 ms in the model (see [Tests and speed](3-testing.md#speed)).

On the Vita, test build 1 ran at 59.9 fps on Amazon ([results](4-on-the-vita.md#version-03-test-build-1)). In the first minute, with the eight cars close together, the game's thread needed 14 to 16 ms on average and up to 21 ms, and the helper up to 13 ms. There the rhythm had to give way about three times a second at worst, 22 and 65 times in the two races. After that the game needed 10 to 14 ms and nothing was repeated. Test build 2, with two and a half periods, gave way 15 times in the first 40 seconds of a race and showed 3 pictures for two periods, and once a few pictures that took the GPU 18 ms made the rest of the race late. Test build 3 catches up after that, and needs 0.7 ms less for the heaviest picture of Amazon than test build 1. On the Vita it gave way 7 times and showed 2 pictures for two periods, all in the first 9 seconds with the start, and nothing in the remaining 4 minutes of the race. From button to picture it took 41 ms all the time; catching up was never needed. Test build 4 was the same: 4 times in the first 10 seconds, once with half a second of late pictures that the display caught up, and nothing after that.

## Source files

Paths are relative to `port/`. Since 22 Dec 2026 the sources have no comments, at the user's word: this document and [Commands, tools and notes](5-commands.md) explain them. The comments they had until then are in the git history, up to commit `e834052`. Third-party code keeps its own: libjpeg-turbo in `src/third_party/`, `pefile` in `recompiler/disasm/`, and the licence notice of `vita.ld`.

| File | Purpose |
|---|---|
| `generate_sc76.py` | Translates the game files to C++ in `generated/`. `NATIVE` lists the functions that are rewritten by hand |
| `single.txt` | Functions that calculate in single precision (see below) |
| `aligned.txt` | Functions that may read a float with one instruction, because their data lies at multiples of four |
| `build.py` | Compiles everything into `build/sc76.vpk`. With `--game-files` also `build/sc76_with_game.vpk`, with the game in `app0:SuperChix76/`, for the owner's own Vita only |
| `src/port/main.cpp` | Start: inserts the disc, installs the game from it if needed, checks the SHA-256 of the game files, writes the fixed settings into `hcgs.ini`. Takes the game files from `ux0:data/SuperChix76/`, else from the installer |
| `src/port/install.cpp`, `inflate.cpp`, `install_files.h` | Since version 0.4: installs the game from the InstallShield 6 cabinets in `apps/` of the CD image when `HotChix2.exe` is missing. `install_files.h` lists the 1,166 files with their index in `data1.hdr`, size and SHA-256, made by `scripts/install_list.py`; it holds no game data. Files already there are kept, and so are `gameprgs.bin` and `hcgs.ini`. `HotChix2.exe` comes last, so an interrupted install starts again |
| `src/port/did3d.cpp` | Renderer that replaces `did3d.dll`, the helper and the proportions on the display |
| `src/port/pace.cpp` | The rhythm of the pictures and the game's clock |
| `src/port/disc.cpp`, `cdaudio.cpp` | Drive D: and the CD music player, reading the `.cue` and `.bin` files |
| `src/port/wave.cpp`, `winapi_extra.cpp` | WAV files, IMA ADPCM, and Windows functions the runtime did not have |
| `src/port/input.cpp` | Buttons, touch screen and test scripts |
| `src/port/mainloop.cpp` | Work done on every pass of the game's main loop: saves options and progress, hides the mouse pointer, changes the first page and the Options page. A page is looked at again when it gets its name, which after a race comes later than the page itself |
| `src/port/mesh.h`, `fastmesh.cpp` | The way of a mesh from the game to the helper |
| `src/port/fastlamps.cpp`, `fastlight.cpp`, `fastdraw.cpp` | Light of the lamps, reflections, coordinates, clipping and mist with NEON |
| `src/port/fastworld.cpp` | Functions that go through the scene and find the ground under the cars, with NEON |
| `src/port/fastgame.cpp` | Functions of the race itself: the shapes the cars collide with, boxes, matrices, the ground under a point, the list of objects of every picture, the marks of the tyres, the lights near the cars |
| `src/port/fastload.cpp` | 13 functions for loading, and the hidden flight along the track |
| `src/port/preload.cpp` | Reads the `data` folder into memory in the background and logs loading times |
| `src/port/pictures.cpp` | Decodes JPEG files ahead of time on idle cores with libjpeg-turbo from `src/third_party/jpeg/` |
| `src/port/guestcode.h`, `neon.h` | Helpers for the `fast*.cpp` files |
| `src/port/filecheck.cpp` | Checks that all game files are there and names missing ones on the screen |
| `src/port/notice.cpp` | Messages on the screen: missing files, missing disc, the game's message boxes, the progress of the install. The picture of the progress stays in memory (2 MB): Vita3K crashes when a picture the display showed is freed |
| `src/port/record.cpp`, `snapshot.cpp` | Comparison and timing of pictures for tests, off by default |
| `src/port/autopilot.cpp` | Drives along the road by itself, for tests only |
| `src/port/calltrace.cpp`, `functiontrace.cpp` | Debugging tools, off by default |
| `src/port/watchdog.cpp` | Since version 0.5: when no picture came for 3 seconds of a race, logs what the game's thread and the helper do and the values of the player's car |
| `src/lib/` | UG1VITA's Win32 runtime with additions: 3D sound, DirectInput, CD drive, thread waits. `file.cpp` lists and reads what only the installer has under the names of the data folder, and copies such a file there before the game changes it |
| `src/platform/` | UG1VITA's layer for the Vita: threads, GPU, files, log |
| `assets/` | Plain LiveArea pictures, used when `../livearea/` does not exist |

## How the code became faster

| Change | Effect |
|---|---|
| The helper lights and places the meshes | Takes 4 to 7 ms per picture off the game's thread |
| Counts from test races (`build.py --count`, `tests/train.sh`) tell the compiler which branches are taken | The code for a picture lies together in memory, and the processor waits less for instructions |
| The 563 functions in `single.txt` use 32-bit floating point | The game runs the x87 unit in single precision during a race, as Direct3D sets it on a PC. The translation emulated this with 64-bit numbers and rounding. The results are the same |
| Functions rewritten with NEON | See [Tests and speed](3-testing.md#speed) |
| GPU programs and memory for command lists are made at the start | They were made in the first seconds of a race, where they caused short stutters |
| Version 0.3: the x87 depth of `_CIpow` (`0x4a0ff0`) is declared in `generate_sc76.py` | Seven functions of the car physics keep their x87 values in locals instead of `cpu.fpu`. 0.7 ms less in a heavy picture of Desert, 0.5 of it in `0x42f3b0` |
| Version 0.3: 19 more functions written natively (`fastgame.cpp`), and two native ones faster: the pool search keeps where it found an object, the reflections search a part's name without the C library | 2.5 ms less in a heavy picture of Desert |
| Tried and dropped: `0x481a10`, which passes a message to the parents of an object, written natively | No faster: the calls of the functions it passes the message to take the time |
| Tried and dropped: the translated code at `-Os` | 0.8 ms slower than `-O2`, although the code is 18% smaller |
