# Results on the Vita

Version 0.1 was installed and played on 20 Dec 2026 and version 0.2 on 21 Dec 2026, both with the CPU at 444 MHz.

Test builds 1 to 4 of version 0.3, at 60 fps, were played on 21 Dec 2026. Version 0.3 was published the same day with the installer of test build 6. Test build 1 of version 0.4 was sent the same day with only the `.cue` and `.bin` in `ux0:data/SuperChix76/` (all three files compared by hash; the folder before it is in `../vita/backup/superchix76_2026-12-21_before_0.4test1/`). The user installed the game from the image with it, played and found it normal; it was published as version 0.4 the same day. Its log was not read, because the FTP server was closed by then. Test build 5 was sent the same day and has not been played. Test build 6, the same with the game inside the installer, was sent the same day for the owner's own Vita. Before it was installed, `ux0:data/SuperChix76/` was removed at the user's word, saves included. Test build 1 of version 0.5 was sent and played on 22 Dec 2026, as `ux0:/downloads/SuperChix76_0.5test1.vpk` and compared by hash. Version 0.4 was installed before it (its `eboot.bin` the same as in the release); the installed app, the log of the hang and the small files the game writes are in `../vita/backup/superchix76_2026-12-22_before_0.5test1/`. It was published the same day as release `v0.5`, a pre-release for now ([New releases](1-game.md#new-releases)).

## Version 0.5, test build 1

On 22 Dec 2026 the user installed test build 1 of version 0.5 and played one race, the first of the championship: Desert backward, as the first race in the log of version 0.4 (the same menu pages and music track 4), 3.5 minutes ([log](../analysis/vita_logs/sc76_2026-12-22_v0.5test1.log)). The user saw the hub of the speedometer round.

| Subject | Result |
|---|---|
| Speedometer | The red hub is round |
| Frame rate | 58.9 fps on average (12,372 pictures in 210 seconds). 15 of the 21 ten-second spans at 59.5 or more; four at 51.7 to 57.2 fps, where the game's thread needed 15 to 18.6 ms a picture |
| The same race with version 0.4 | 58.7 fps on average, six spans at 52.8 to 58.8 fps in the same places, the game's thread at most 18.6 ms. The new build costs nothing that can be measured |
| Button press to picture | 39 to 42 ms |
| Watchdog | No line: the picture never stopped |
| Loading | Menu 2.2 s and 1.2 s. Race 3.5 s, not about 2.1 s: the race began before the data folder was read into memory, which pauses during a race. It was done after 227 s instead of 17 s, and the race waited for 17 pictures. Version 0.3 test build 3 shows the same |
| Errors | None |

## Version 0.4, a hang

On 21 Dec 2026 the user played version 0.4 for about 15 minutes and the game hung in the fifth race; the user closed it ([log](../analysis/vita_logs/sc76_2026-12-21_v0.4_hang.log)). There is no crash dump.

| Subject | Result |
|---|---|
| Races | Desert backward, England twice, Desert backward again, then England. All four before ran to the end |
| The hang | In the fifth race, about 117 seconds after the start, right after the game started the music of the track again (`cd: play track 5`). In the two England races before, the music started again only at its end, after about 150 seconds |
| Before the hang | 59.9 fps, the game's thread 11 to 15 ms, no errors |
| Desert backward | Some ten-second spans at 41 to 55 fps, the game's thread 17 to 18 ms on average. Version 0.3 had been measured on Amazon only |
| Loading | Race 2.1, 2.1, 2.4, 2.7 and 2.9 s, menu 1.2, 1.4, 1.5 and 1.7 s: longer after each race, as noted for version 0.1 below, now over five races |

The user said the car had just crashed, the picture stood still and the sound went on, and that it happened for the first time. A crash makes the game start the music of the track again, so the restart in the log was probably the crash. In Vita3K nine crashes into the walls on England did not hang the game ([tests](3-testing.md#version-05-test-build-1)). The cause is not known yet. Since test build 1 of version 0.5 the log shows, 3 seconds after the picture stops in a race, what the game's thread and the helper do, and the values of the player's car (`watchdog:` lines, `src/port/watchdog.cpp`).

## Version 0.3, test build 4

One race on Amazon, 4.5 minutes, CapUnlocker on ([log](../analysis/vita_logs/sc76_2026-12-21_v0.3test4.log)). The installed game was compared with test build 4 by hash:

| Subject | Result |
|---|---|
| Frame rate | 59.9 fps in every line of the log |
| Rhythm gave way | 4 times, and 2 pictures stayed for two periods, all in the first 10 seconds with the start. There 36 pictures in a row were late, until the display caught up half a second later. None in the remaining 4 minutes |
| Button press to picture | 41 ms, 42 ms on average in the first 10 seconds |
| Game's thread per picture | 14.2 ms on average in the first 10 seconds, 20 ms at most. 9 to 14 ms later, 18 ms at most |
| Helper per picture | 12.6 ms on average at the start, 6 to 9 ms later |
| GPU | 7 to 13 ms per picture. The game never waited for it |
| Loading | Race 1.9 s, menu 1.2 to 1.4 s |
| Errors and crashes | None |

The player confirmed that the three faults are gone: "Go!", the brake lights and the loading picture after the finish.

Test build 5 is test build 4 with more in the log: each time the rhythm gives way or catches up, with the state of the game and the time of the last four pictures. It is meant for a race with `use_core3=off` in `sc76.cfg`, to see how the game runs on a Vita without CapUnlocker. The player asked whether more tests are needed: for their own Vita they are not, so that test is left for later and `sc76.cfg` is back to `timing_log=on`.

## Version 0.3, test build 3

One race on Amazon, 4 minutes 25 seconds ([log](../analysis/vita_logs/sc76_2026-12-21_v0.3test3.log)):

| Subject | Result |
|---|---|
| Frame rate | 59.9 fps in every line of the log |
| Rhythm gave way | 7 times, and 2 pictures stayed for two periods, all in the first 9 seconds with the start. None after that |
| Button press to picture | 41 ms all the time. The display never had to catch up |
| Game's thread per picture | 14.1 ms on average in the heaviest 10 seconds, 17 ms at most. 9 to 11 ms in the second half of the race |
| Helper per picture | 10.2 ms on average at most, 5 to 9 ms later |
| GPU | 8 to 13 ms per picture. The game never waited for it |
| Loading | Race 2.4 s, menu 1.3 s |
| Errors and crashes | None |

The player saw three faults of the picture. Test build 4 corrects them ([How the port works](2-port.md#what-differs-from-the-original)):

| Fault | Cause |
|---|---|
| After the finish, the loading picture had a second one beside it | After a race the game lays a page for 640x480 over one for 960x544. Beside the 4:3 page the older one showed |
| The brake lights were not in the middle of the lamps | The flares were moved and narrowed like the instruments |
| "Go!" before the start broke apart | Its three letters were placed one by one like instruments, and a letter that grew past a third of the width jumped to the side |

Test build 4 also takes "Exit" off the first page after a race was left, as at the start.

## Version 0.3, test build 2

One race on Amazon ([log](../analysis/vita_logs/sc76_2026-12-21_v0.3test2.log)). Each picture appears two and a half periods after its begin:

| Subject | Result |
|---|---|
| Frame rate | 59.9 fps, apart from the first ten seconds with the loading (55.9) |
| Rhythm gave way | 15 times, all in the first 40 seconds. 3 pictures stayed for two periods unplanned |
| Button press to picture | 41 ms. For the last 15 seconds 58 ms, after a few pictures that took the GPU 18 ms instead of 7 to 9 |
| Game's thread per picture | 10 to 15 ms on average, 20 ms at most |
| Helper per picture | Up to 12.7 ms at the start, 5 to 9 ms later |
| Errors and crashes | None |

Test build 3 lets the display catch up after late pictures, and needs less time for the game's thread ([How the port works](2-port.md#60-fps)).

## Version 0.3, test build 1

Two races on Amazon, the first of the championship and the same once more, CapUnlocker on, `timing_log=on` ([log](../analysis/vita_logs/sc76_2026-12-21_v0.3test1.log)):

| Subject | Result |
|---|---|
| Frame rate | 59.9 fps in every line of the log, apart from two at the start of a race (58.5 and 56.7) |
| Game's thread per picture | 14 to 16 ms on average in the first minute, 21 ms at most. 10 to 14 ms after that |
| Helper per picture | Up to 12.8 ms in the first minute, 5 to 9 ms after that. The game waited for it 1 ms per picture at most |
| Pictures that stayed on the display for two periods | 22 and 65 in the two races, all but one in the first minute |
| Late pictures | After the first minute nearly all, one period late but evenly spaced |
| Button press to picture | 50 ms while the pictures were late, 33 ms otherwise |
| GPU | 7 to 9 ms per picture. The game never waited for it |
| Loading | Race 1.9 and 2.1 s, menu 1.2 to 1.5 s |
| Errors and crashes | None |

The player found it very smooth and comfortable. Test build 2 shows each picture half a period later, at a steady 42 ms after the button press, so that one slow picture no longer makes all later ones late ([How the port works](2-port.md#the-rhythm-of-the-pictures)).

## Version 0.2

One championship race on Amazon with a pause, CapUnlocker on ([log](../analysis/vita_logs/sc76_2026-12-21_v0.2.log)):

| Subject | Result |
|---|---|
| Frame rate | 40.0 fps in every line of the log, in the race and in the menus |
| Delayed pictures | None |
| Pictures late on the display | 7 of 12,305: 2 at the start of the race and 5 in the ten seconds in which the game was paused |
| Game's thread per picture | 11 to 16 ms on average, 19 ms at most. 25 ms are available |
| Helper per picture | 5 to 10 ms, 12.7 ms in the first ten seconds |
| Waiting for the helper or the GPU | Almost none |
| Button press to picture | 46 ms, 50 ms at most |
| Loading | Menu 1.5 s at the start and 1.2 s after the race, race 1.9 s |
| Errors and crashes | None. The last log of version 0.1 had 34 error lines |

The player found it very steady and asked about 60 fps. See [How the port works](2-port.md#60-fps).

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

## The figures in the log

Since version 0.2 each `did3d:` line tells how even the pictures were since the last line. The limits are for 60 fps; at 40 fps a picture may take 25 ms.

| Text | Meaning | Good |
|---|---|---|
| `game 14.2 ms (longest 19)` | Time the game's thread needed for a picture | Below 16.7. A longer one is still on time if the next ones are short |
| `helper 6.1` | Time of the helper per picture | Below 12 |
| `waited for it 0.0`, `for the GPU 0.0` | Time the game's thread stood still | Near 0 |
| `0 delayed` | How often the rhythm had to give way. A picture stays for two periods each time | 0, or a few at the start of a race |
| `0 caught up` | How often the display caught up after late pictures. Since test build 3 of version 0.3 | 0, or a few |
| `pace: gave way at picture ...` | With `timing_log=on`, since test build 5 of version 0.3: each time the rhythm gave way or caught up, how many pictures after the rhythm began (the count before the start takes about 210), the state of the game (`d` and `e` before the start, `f` the race), and how long the game took for the last four pictures. At most 60 lines | None |
| `0 late` | Pictures that missed their moment on the display | The same |
| `0 repeated of 600` | Pictures that stayed on the display longer than planned, and the number of pictures. Since version 0.3 | The same |
| `watchdog: no picture for 3000 ms` | Since test build 1 of version 0.5: the picture stopped in a race. The next lines give the state of the game's thread and the helper (status 0x1 runs, 0x8 waits; what it waits for; how much of 100 ms it ran: all of it means a loop), the shared work, and the player's car | Never there |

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

Version 0.2 was on the Vita from 21 Dec 2026, installed from `ux0:/downloads/SuperChix76.vpk`. Copies are in `releases/v0.2/` and in `emu/`. The state before it is in `../vita/backup/superchix76_2026-12-21_before_v0.2/`: the installer and `eboot.bin` of version 0.1 build 2, the saves and the last log of version 0.1. Build 2 is also in `releases/build2/` and, as published, in `releases/v0.1-build2/`. Build 1, with the saves and the log from before that update, is in `../vita/backup/superchix76_2026-12-20_before_build2/`.

The test builds of version 0.3 were sent as `ux0:/downloads/SuperChix76_0.3test.vpk` (build 1) and `SuperChix76_0.3test2.vpk` to `SuperChix76_0.3test5.vpk`. They are in `releases/0.3-test1/` to `releases/0.3-test5/`. At the user's word these five and `SuperChix76.vpk` of version 0.2 were removed from `ux0:/downloads/` on 21 Dec 2026, after each was found the same as its copy in `releases/` (`../vita/backup/superchix76_2026-12-21_old_vpks/manifest.txt`). For them `ux0:/data/SuperChix76/sc76.cfg` held `timing_log=on` (a copy is in `../vita/backup/superchix76_2026-12-21_before_core3_test/`). It went with the folder (below). For the test without CapUnlocker, `releases/0.3-test5/sc76.cfg` (`timing_log=on` and `use_core3=off`) can be sent for that race only, now with test build 6, which has the same log. Nothing was on the Vita under these names before.

Test build 6 is in `ux0:/downloads/SuperChix76_0.3test6_with_game.vpk` (197 MB, `releases/0.3-test6/`). It contains the game and is only for the owner's own Vita. VitaShell needs about 230 MB free beside the file to install it. Files in `ux0:data/SuperChix76/` come before those of the installer. Before it was installed, the user had `ux0:data/SuperChix76/` removed on 21 Dec 2026, saves included. All 1177 files were read first: 1165 are the same as in the installer, and the other 12 (`gameprgs.bin`, `hcgs.ini`, `data/menu/menu.bin`, `registry.txt`, `sc76.cfg`, `sc76.log`, `windows/` and `disc/`) are in `../vita/backup/superchix76_2026-12-21_before_removing_data/`, whose `manifest.txt` names every file with its SHA-256. The port makes the folder again when it starts. From now on every update has to be an installer with the game: installing `SuperChix76.vpk` replaces the app, and the game files with it. To have the game in the data folder again, send it with `scripts/to_vita.sh data`.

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
- `rhythm=40` in `sc76.cfg` gives the 40 fps of version 0.2, for comparison.
- `sc76.cfg` is for tests only. The settings for players in version 0.1 (`music_volume`, `effects_volume`, `fit_4_3`) are gone by decision of 20 Dec 2026. The log names them as unknown if they are still in the file.
- PSVshell keeps its profiles in `ur0:/data/PSVshell/profiles/`, one file of 28 bytes per title. There is none for `SCHIX0076`. The port sets 444 MHz itself.
