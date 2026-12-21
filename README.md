# SuperChix '76 on PS Vita

A native PS Vita port of SuperChix '76, a Windows racing game from 2000 by Fiendish Games and Small Rockets. The game's x86 code is translated to C++ ahead of time and compiled for ARM. A new renderer replaces the DirectX one. Nothing is emulated while you play.

| | |
|---|---|
| ![The page where you choose a driver](docs/images/drivers.jpg) | ![A race on the Amazon track](docs/images/amazon.jpg) |
| ![A race in the desert](docs/images/desert.jpg) | ![A race in England](docs/images/england.jpg) |
| ![A race in San Francisco at night](docs/images/san-francisco.jpg) | ![Cop Chase](docs/images/cop-chase.jpg) |

Pictures of version 0.5 in Vita3K at 960x544, the size of the Vita's display.

This is an unofficial fan port, made without permission from the rights holder. The game's licence forbids redistribution and derivative works, and the installer under Releases contains translated game code and game artwork. See [docs/1-game.md](docs/1-game.md).

## Status

Version 0.5 of 22 Dec 2026. Races run at 60 fps on a Vita, with short drops in a few heavy places. They are drawn at 960x544 with the highest detail, and nothing on the screen is stretched. At the first start the port installs the game from the image of your own CD.

| Measured on the Vita | Version 0.1 | Version 0.3 | Version 0.5 |
|---|---|---|---|
| Frame rate in a race | 42 to 47 fps on average, 29.5 in the slowest second, at uneven intervals | 59.9 fps, at even intervals after the first 10 seconds | 58.9 fps on average: 59 to 60 in 17 of the 21 ten-second spans, 52 to 57 in the other four |
| Time of the game's thread for a picture | Up to 34 ms | 9 to 14 ms on average, up to 20, of 16.7 available | 15 to 18.6 ms in the heavy places, of 16.7 available |
| Loading a race | 2.3 to 3.0 seconds (about 12 before build 2) | 1.9 seconds | 3.5 seconds, because the race began before the game's files were read into memory. Version 0.4 took 2.1 to 2.9 seconds |
| Returning to the menu | 1.2 to 1.5 seconds (12.4 before build 2) | 1.2 to 1.4 seconds | 1.2 seconds |

Version 0.1 was measured on Amazon and Desert, version 0.3 in one race on Amazon, and version 0.5 in one race on Desert backward, which is heavier. Versions 0.3 and 0.5 were measured with CapUnlocker; without it, they have not been measured on a Vita yet. See [How the port works](docs/2-port.md#what-differs-from-the-original) and [Results on the Vita](docs/4-on-the-vita.md).

Version 0.1 was played on a Vita on 20 Dec 2026. Version 0.2 of 21 Dec 2026 ran at a steady 40 fps, removed "Exit" and all options except the sounds, and stopped stretching anything on the screen; it was not published. Version 0.3 of the same day brought 60 fps and corrected the loading picture after the finish, the brake lights and "Go!" before the start. Version 0.4, also of 21 Dec, installs the game from the image of your CD. Version 0.5 of 22 Dec keeps the needle of the speedometer straight, with a round hub, and writes more to the log if the picture stops in a race.

The port is in the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store since 20 Dec 2026, now with version 0.4. Version 0.5 is a pre-release under Releases and is not in the store yet ([New releases](docs/1-game.md#new-releases)).

## Install

You need a Vita with HENkaku or Enso, VitaShell, and an image of your own SuperChix '76 CD. Neither this repository nor the installer contains the game files or the disc image.

1. Install `SuperChix76.vpk` from the Releases page with VitaShell.
2. Copy the image of your CD (`.cue` and `.bin`) to `ux0:/data/SuperChix76/`. Make the folder if it is not there. Since version 0.4 the port installs the game from the image at the first start, as the CD's own setup does on a PC: 1,166 files, 23 MB, each compared with its SHA-256. With version 0.3 and earlier, copy the installed game folder of the CD edition there as well. If something is missing, the game says so on the screen.
3. Optional: install [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker). The port then uses the fourth CPU core as well.

`scripts/to_vita.sh` sends the files from a Mac over VitaShell's FTP server.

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

## Build

You need [VitaSDK](https://vitasdk.org) in `tools/vitasdk/`, a Python environment in `tools/venv/` (`pip install -r port/recompiler/requirements.txt unicorn numpy Pillow`), and the CD edition's files in `original/game/_dir0/`.

```zsh
cd port
for m in d5use d5usex disw8r sc76; do
  ../tools/venv/bin/python generate_sc76.py --module $m --game ../original/game/_dir0 --out generated/$m
done
../tools/venv/bin/python build.py --release -j 8
```

This takes about five minutes and writes `build/sc76.vpk`. For the same speed as the released installer, count branches first ([Commands](docs/5-commands.md#commands)). Without a `livearea/` folder, which `scripts/livearea.py` makes from the game's own pictures, the installer gets the plain icons in `port/assets/`.

`build/sc76.vpk` never contains game files. With `--game-files <folder>` (a folder laid out like `ux0:data/SuperChix76/`, with the CD image) `build.py` also writes `build/sc76_with_game.vpk`, which installs the game with the port: one installer of about 200 MB instead of the files in `ux0:data/`. It contains the game, so it is only for the owner's own Vita and is never published or given to anyone. Files in `ux0:data/SuperChix76/` still come first, and saves and settings are written there.

## Folders

| Folder | Contents | In git |
|---|---|---|
| `port/` | The port: `src/`, `include/`, `recompiler/`, `shaders/`, `tests/` | Yes |
| `port/generated/`, `port/build/`, `port/tmp/` | Translated code, compiled files, test results | No |
| `docs/` | Documents, and the pictures of this page in `docs/images/` | Yes |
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

## Documents

1. [The game, its files and its licence](docs/1-game.md)
2. [How the port works](docs/2-port.md)
3. [Tests and speed](docs/3-testing.md)
4. [Results on the Vita](docs/4-on-the-vita.md)
5. [Commands, tools and notes](docs/5-commands.md)

## Credits

The recompiler and the runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun (MIT, [licence](port/LICENSE.ug1vita)). JPEG files are decoded with [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) 2.1.5.1 ([licence](port/src/third_party/jpeg/LICENSE.md)). Built with [VitaSDK](https://vitasdk.org) and tested with [Vita3K](https://vita3k.org).
