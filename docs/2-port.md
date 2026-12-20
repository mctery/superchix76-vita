# How the port works

The x86 code is translated to C++ ahead of time (static recompilation), the same way the NFS Underground port does it. The recompiler and the Win32 runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) 1.0.2 (MIT). Its source is outside this repository in `../vita/nfs/source/ug1/`. A Vita version of `did3d.dll` was written from scratch, so DirectX 6 does not have to be recreated.

- Four files are translated without patches: `HotChix2.exe`, `d5use.dll`, `d5usex.dll` and `disw8R.dll`.
- The disc check is translated with the rest and works as it did. Drive D: reads your own disc image. Do not replace `D5AppIsLocked` with a function that always passes.
- One value in memory is changed: the resolution table at `0x4bc158` offers 960x544 instead of 1024x768, so races fill the screen without stretching.

## Source files

Paths are relative to `port/`.

| File | Purpose |
|---|---|
| `generate_sc76.py` | Translates the game files to C++ in `generated/` |
| `build.py` | Compiles everything into `build/sc76.vpk` |
| `src/port/main.cpp` | Start: checks the SHA-256 of the game files, inserts the disc, sets the first options (joystick, 960x544) |
| `src/port/did3d.cpp` | Renderer that replaces `did3d.dll` |
| `src/port/disc.cpp`, `cdaudio.cpp` | Drive D: and the CD music player, reading the `.cue` and `.bin` files |
| `src/port/wave.cpp`, `winapi_extra.cpp` | WAV files, IMA ADPCM, and Windows functions the runtime did not have |
| `src/port/input.cpp` | Buttons, touch screen and test scripts |
| `src/port/mainloop.cpp` | Work done on every pass of the game's main loop: saves options and progress, hides the mouse pointer, detects the Options page |
| `src/port/fastdraw.cpp`, `fastlight.cpp`, `fastlamps.cpp`, `fastworld.cpp` | The 24 game functions that cost the most time in a race, rewritten with NEON. Results match the translated code bit for bit |
| `src/port/fastload.cpp` | 13 more functions for loading, and the hidden flight along the track |
| `src/port/preload.cpp` | Reads the `data` folder into memory in the background and logs loading times |
| `src/port/pictures.cpp` | Decodes JPEG files ahead of time on idle cores with libjpeg-turbo from `src/third_party/jpeg/` |
| `src/port/guestcode.h`, `neon.h` | Helpers for the `fast*.cpp` files |
| `src/port/filecheck.cpp` | Checks that all game files are there and names missing ones on the screen |
| `src/port/notice.cpp` | Messages on the screen: missing files, missing disc, the game's message boxes |
| `src/port/record.cpp`, `snapshot.cpp` | Frame comparison and timing for tests, off by default |
| `src/port/autopilot.cpp` | Drives along the road by itself, for tests only |
| `src/port/calltrace.cpp`, `functiontrace.cpp` | Debugging tools, off by default |
| `src/lib/` | UG1VITA's Win32 runtime with additions: 3D sound, DirectInput, CD drive, thread waits, master volume |
| `assets/` | Plain LiveArea pictures, used when `../livearea/` does not exist |
