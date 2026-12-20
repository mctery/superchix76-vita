# How the port works

The x86 code is translated to C++ ahead of time (static recompilation), the same way the NFS Underground port does it. The recompiler and the Win32 runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) 1.0.2 (MIT). Its source is outside this repository in `../vita/nfs/source/ug1/`. A Vita version of `did3d.dll` was written from scratch, so DirectX 6 does not have to be recreated.

- Four files are translated without patches: `HotChix2.exe`, `d5use.dll`, `d5usex.dll` and `disw8R.dll`.
- The disc check is translated with the rest and works as it did. Drive D: reads your own disc image. Do not replace `D5AppIsLocked` with a function that always passes.
- One value in memory is changed: the resolution table at `0x4bc158` offers 960x544 instead of 1024x768, so races have the size of the display.

## What differs from the original

| Subject | Original | Port |
|---|---|---|
| Frame rate | Up to 50 fps in a race, at uneven intervals | 40 fps at even intervals, in races and menus |
| Picture size | Chosen on the Options page | Races are drawn at 960x544. Menus are made for 4:3. They fill the height of the display, and their background goes on to the left and right |
| Instruments in a race | Stretched with the picture | Keep their 4:3 proportions and stay at the side they belong to |
| Options page | Eight settings | Voices, SFX Sound, Engine Sound and Music. The others are fixed: joystick, highest detail, 960x544 |
| Leaving the game | "Exit" on the first page, or the back button | The PS button. "Exit" is gone, and Circle does nothing on the first page |
| Saving | When the player leaves through "Exit" | As soon as something changes |
| Camera flight before the start | Shown | Runs without being shown |

Nothing of the picture is left out. The vertices, colours and textures are the same as in the original, compared picture by picture.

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

The display of the Vita shows 59.94 pictures a second. At 40 fps a picture lasts one and a half of these periods, so pictures are shown for one and for two periods in turn (`pace.cpp`). Three things keep the movement even:

1. Every picture begins one and a half periods after the one before. The buttons are read then.
2. The moment at which it appears is fixed when it begins, 2.5 to 3 periods later. A picture that takes longer than 25 ms can still be on time.
3. The game's clock goes on by the time between two appearances, not by the time it took to calculate them. The cars move exactly as far as the display shows.

Only when the game is more than 7 ms behind does the rhythm move on by a whole period. The log counts this as `delayed`.

50 fps, the limit of the original, does not divide into 60. Pictures were shown for one or two periods in an irregular order, which looks like stutter even when the average is high.

## Source files

Paths are relative to `port/`.

| File | Purpose |
|---|---|
| `generate_sc76.py` | Translates the game files to C++ in `generated/`. `NATIVE` lists the functions that are rewritten by hand |
| `single.txt` | Functions that calculate in single precision (see below) |
| `aligned.txt` | Functions that may read a float with one instruction, because their data lies at multiples of four |
| `build.py` | Compiles everything into `build/sc76.vpk` |
| `src/port/main.cpp` | Start: checks the SHA-256 of the game files, inserts the disc, writes the fixed settings into `hcgs.ini` |
| `src/port/did3d.cpp` | Renderer that replaces `did3d.dll`, the helper and the proportions on the display |
| `src/port/pace.cpp` | The rhythm of the pictures and the game's clock |
| `src/port/disc.cpp`, `cdaudio.cpp` | Drive D: and the CD music player, reading the `.cue` and `.bin` files |
| `src/port/wave.cpp`, `winapi_extra.cpp` | WAV files, IMA ADPCM, and Windows functions the runtime did not have |
| `src/port/input.cpp` | Buttons, touch screen and test scripts |
| `src/port/mainloop.cpp` | Work done on every pass of the game's main loop: saves options and progress, hides the mouse pointer, changes the first page and the Options page |
| `src/port/mesh.h`, `fastmesh.cpp` | The way of a mesh from the game to the helper |
| `src/port/fastlamps.cpp`, `fastlight.cpp`, `fastdraw.cpp` | Light of the lamps, reflections, coordinates, clipping and mist with NEON |
| `src/port/fastworld.cpp` | Functions that go through the scene and find the ground under the cars, with NEON |
| `src/port/fastload.cpp` | 13 functions for loading, and the hidden flight along the track |
| `src/port/preload.cpp` | Reads the `data` folder into memory in the background and logs loading times |
| `src/port/pictures.cpp` | Decodes JPEG files ahead of time on idle cores with libjpeg-turbo from `src/third_party/jpeg/` |
| `src/port/guestcode.h`, `neon.h` | Helpers for the `fast*.cpp` files |
| `src/port/filecheck.cpp` | Checks that all game files are there and names missing ones on the screen |
| `src/port/notice.cpp` | Messages on the screen: missing files, missing disc, the game's message boxes |
| `src/port/record.cpp`, `snapshot.cpp` | Comparison and timing of pictures for tests, off by default |
| `src/port/autopilot.cpp` | Drives along the road by itself, for tests only |
| `src/port/calltrace.cpp`, `functiontrace.cpp` | Debugging tools, off by default |
| `src/lib/` | UG1VITA's Win32 runtime with additions: 3D sound, DirectInput, CD drive, thread waits |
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
