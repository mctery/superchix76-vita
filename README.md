# SuperChix '76 on PS Vita

A native PS Vita port of SuperChix '76, a Windows racing game from 2000 by Fiendish Games and Small Rockets. The game's x86 code is translated to C++ ahead of time and compiled for ARM. A new renderer replaces the DirectX one. Nothing is emulated while you play.

This is an unofficial fan port, made without permission from the rights holder. The game's licence forbids redistribution and derivative works, and the installer under Releases contains translated game code and game artwork. See [docs/1-game.md](docs/1-game.md).

## Status

Version 0.1 was finished and played on a real Vita on 20 Dec 2026. Version 0.2 of the same day is tested in an emulator and has not been played on a Vita yet. The documents here describe version 0.2. The installer under Releases is still version 0.1.

| Measured on the Vita with version 0.1 | Result |
|---|---|
| Frame rate | 42 to 47 fps on average on Amazon and Desert, 29.5 fps in the slowest second |
| Loading a race | 2.3 to 3.0 seconds, was about 12 |
| Returning to the menu | 1.2 to 1.5 seconds, was 12.4 |

Version 0.2 shows 40 pictures a second at even intervals. By calculation the slowest picture found needs 17.6 ms on the Vita's processor, and 25 ms are available. It also removes "Exit" and all options except the sounds, and nothing on the screen is stretched any more. See [How the port works](docs/2-port.md#what-differs-from-the-original).

![A race on the Amazon track](psvitaalive/media/amazon.png)

## Install

You need a Vita with HENkaku or Enso, VitaShell, and the game files from your own CD. Neither this repository nor the installer contains the game files or the disc image.

1. Install `SuperChix76.vpk` from the Releases page with VitaShell.
2. Copy the installed files of the CD edition and the disc image (`.cue` and `.bin`) to `ux0:/data/SuperChix76/`. If a file is missing, the game shows its name on the screen.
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

## Folders

| Folder | Contents | In git |
|---|---|---|
| `port/` | The port: `src/`, `include/`, `recompiler/`, `shaders/`, `tests/` | Yes |
| `port/generated/`, `port/build/`, `port/tmp/` | Translated code, compiled files, test results | No |
| `docs/` | Documents | Yes |
| `scripts/` | Tools for analysis, measuring and installing | Yes |
| `analysis/` | Code map and logs from the Vita | Partly |
| `analysis/decomp/` | Game code decompiled to C | No |
| `original/` | `archives/` zip files, `image/` CD image, `disc/` files on the CD, `game/` installed game, `rip/` online edition | No |
| `livearea/` | Icon and LiveArea pictures made from game artwork | No |
| `releases/` | Finished builds. `build2/` is the one on the Vita, `v0.2/` the new one | No |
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
