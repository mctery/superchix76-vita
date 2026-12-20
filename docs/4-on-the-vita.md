# Results on the Vita

Version 0.1 was installed and played on 20 Dec 2026. The CPU ran at 444 MHz. Version 0.2 has not been on a Vita yet.

## Frame rate of version 0.1

First log, build 1, one race on Amazon of about 4.5 minutes ([log](../analysis/vita_logs/sc76_2026-12-20_first.log)):

| Subject | Result |
|---|---|
| Frame rate | 46 fps on average, 36 fps at the start with eight cars, close to the cap of 50 in the second half |
| Slowest frame in the race | 32.6 ms |
| Button press to new frame | 31 to 48 ms on average |
| GPU | 5 to 9 ms per frame. The CPU is the limit |
| Crashes and errors | None |

Second log, build 2, the whole first championship without a crash ([log](../analysis/vita_logs/sc76_2026-12-20_build2.log)):

| Race | Average | Lowest sample |
|---|---|---|
| Amazon | 47.4 fps (46.9 with build 1) | 36.0 |
| Amazon backward | 42.4 fps | 29.5, one sample of 42 |
| Desert | 45.2 fps | 34.7 |

The `did3d: ... fps` line in the log covers a single second and is written every ten seconds. Tests in the emulator show that the game does not slow down with the number of races played.

## Why version 0.1 was not smooth

| Cause | Change in version 0.2 |
|---|---|
| Between 30 and 50 fps, pictures stay on the 60 Hz display for one or two periods in an irregular order. This is visible all the time, even at 47 fps | 40 fps in a fixed rhythm ([How the port works](2-port.md#the-rhythm-of-the-pictures)) |
| The game moved the cars by the time the last pictures took to calculate, averaged over 20 of them, not by the time they were shown | The game's clock follows the display |
| All calculation ran on one core. The slowest pictures took 34 ms | A second core does the light and the coordinates, and the rest is faster |
| In the first seconds of a race the port made GPU programs and got more memory for command lists, 12 times in the first race | Both are done when the game starts |

Two suspects turned out to be innocent. The log is written by a thread of its own. The longest times in the log of version 0.1, 129 to 291 ms at the start of each race, are no stutter: they count from the last look at the buttons before the hidden camera flight.

## What to look at in the next log

Each `did3d:` line now tells how even the pictures were since the last line:

| Text | Meaning | Good |
|---|---|---|
| `game 14.2 ms (longest 19)` | Time the game's thread needed for a picture | Longest below 25 |
| `helper 6.1` | Time of the helper per picture | Below 12 |
| `waited for it 0.0`, `for the GPU 0.0` | Time the game's thread stood still | Near 0 |
| `0 delayed` | How often the rhythm had to give way | 0, or a few at the start of a race |
| `0 late of 400` | Pictures that missed their moment on the display | The same |

The time from a button press to the picture is about 44 ms, as before.

The CPU stays at 444 MHz by decision of 20 Dec 2026. 500 MHz in PSVshell would make heavy scenes about 10% faster.

## Loading times

| Wait | Build 1 | Build 2 | Calculated for build 2 |
|---|---|---|---|
| Race on Amazon | About 12 s, plus 1 to 2 s of camera flight | 2.3 s, twice | 1.4 s |
| Race on Desert | Not measured | 3.0 s | 1.4 s |
| Menu after a race | 12.4 s | 1.2, 1.3 and 1.5 s | 0.6 s |
| Menu at the start | 12.4 s | 2.2 s, 15 pictures were not ready in time | 0.6 s |

The times for build 2 come from the second log and do not include the hidden camera flight, calculated at 0.1 to 0.2 seconds. The model from [Tests and speed](3-testing.md#speed) came out too low by a factor of about 2 here, because it assumes that all data is in the cache.

The menu took slightly longer after each race: 1.2, 1.3 and 1.5 seconds. The cause is not known. It is not a build-up of work: the number of memory blocks stays the same after eight restarts, and the CPU work for loading the menu is the same after long drives (2,567 and 2,566 ms). Look at it again if later logs show a further rise.

## Why loading was slow

The CPU was the bottleneck. Reading from the memory card took about 2 of the 12 seconds. The rest was decoding JPEG files (62% of the CPU time for the menu, 35% for a race) and setting up the track and the cars.

Build 2 changes four things:

1. JPEG files are decoded with libjpeg-turbo instead of the game's `d5use.dll`. All 300 pictures of the menu and Amazon come out identical. Cores 1 to 3 decode them ahead of time. Menu pictures stay in memory, and the pictures of a track are decoded as soon as the player chooses it.
2. The whole `data` folder (1,151 files, 21 MB) is read into memory while the game starts and while the player is in the menu. Reading stops during a race. A file the game needs earlier is read at once.
3. Thirteen functions used for loading were rewritten. The game's memory after loading matches the translated code for the menu and four tracks, apart from unused bytes after texts and temporary values.
4. The camera flight is not shown, and the loading screen is not redrawn for every picture the game removes from it.

This uses about 59 MB more memory: 22 MB for files, from the phycont area that nothing else uses, and 37 MB for pictures. If there is not enough, the port reads files the old way.

Settings in `sc76.cfg` for tests: `preload=0` turns reading ahead off, `picture_helpers=0` turns decoding ahead off, and `preload_delay=<ms>` simulates a slow card. The log has the lines `loading: menu in ... ms`, `loading: race in ... ms` and `preload: ... in memory after ... ms`.

## Builds and saves

Build 2 of version 0.1 is on the Vita. Copies are in `releases/build2/` and, as published, in `releases/v0.1-build2/`. Build 1, with the saves and the log from before the update, is in `../vita/backup/superchix76_2026-12-20_before_build2/`. Version 0.2 is in `releases/v0.2/` and in `emu/`.

Each version can be installed over the others. Saves are in `ux0:/data/SuperChix76/` and are not touched, except for the settings in `hcgs.ini` that are now fixed.

## Sending files

Open the FTP server in VitaShell, then run [to_vita.sh](../scripts/to_vita.sh) from the repository's main folder. Add the address at the end if it has changed.

```zsh
scripts/to_vita.sh vpk      # the installer, to ux0:/downloads/SuperChix76.vpk. Install it by hand in VitaShell
scripts/to_vita.sh data     # game files and disc image, 214 MB, about 3 minutes. Refuses if the folder exists, because of the saves
scripts/to_vita.sh check    # reads everything back and compares it, about 3 minutes
```

## Logs and settings

- The log is `ux0:/data/SuperChix76/sc76.log`. Every start overwrites it. A crash also leaves `ux0:/data/psp2core-*-eboot.bin.psp2dmp`.
- `timing_log=on` in `sc76.cfg` adds a `perf:` line every five seconds.
- `sc76.cfg` is for tests only. The settings for players in version 0.1 (`music_volume`, `effects_volume`, `fit_4_3`) are gone by decision of 20 Dec 2026. The log names them as unknown if they are still in the file.
- PSVshell keeps its profiles in `ur0:/data/PSVshell/profiles/`, one file of 28 bytes per title. There is none for `SCHIX0076`. The port sets 444 MHz itself.
