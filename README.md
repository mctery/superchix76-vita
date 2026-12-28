# SuperChix '76 on PS Vita

An unofficial port of SuperChix '76, a racing game for Windows from 2000 by Fiendish Games and Small Rockets. Pick one of eight drivers and one of eight American muscle cars, win three Rally Race championships to open new circuits, or race one rival in Cop Chase while police cars try to slow you both down.

The game's own code is translated to C++ and runs natively on the Vita at 960x544 and up to 60 fps. The game files are not included.

| | |
|:---:|:---:|
| ![The page where you choose a driver](docs/images/drivers.jpg) | ![A race in the Amazon jungle](docs/images/amazon.jpg) |
| Drivers | Amazon |
| ![A race in the desert](docs/images/desert.jpg) | ![A race in England](docs/images/england.jpg) |
| Desert | England |
| ![A race in San Francisco at night](docs/images/san-francisco.jpg) | ![Cop Chase](docs/images/cop-chase.jpg) |
| San Francisco | Cop Chase |

## Install

You need:

- a PS Vita with HENkaku or Enso, and VitaShell
- an image of your own SuperChix '76 CD (`.cue` and `.bin`); the online edition is not supported
- about 220 MB of free space on the memory card

Steps:

1. Copy the `.cue` and `.bin` to `ux0:data/SuperChix76/` on the Vita.
2. Install `SuperChix76.vpk` from the [latest release](https://github.com/mctery/superchix76-vita/releases/latest) with VitaShell, or get the port from the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store.
3. Start the game. The first start installs the game from the image.

Keep the image on the Vita: the game checks for its CD and plays the music from it. To update, install the new VPK over the old one; the progress is kept.

[CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) is optional and lets the port use the fourth core.

## Controls

| Button | In a race | In menus |
|---|---|---|
| Left stick, D-pad | Steer | Move |
| Cross | Accelerate | Select |
| R | Accelerate | |
| Square, L | Brake, reverse | |
| Circle | Handbrake | Back |
| Triangle | Camera | |
| Select | Horn | |
| Start | Pause | Next, start the race |
| Touch | | Select |

The PS button leaves the game. The progress is saved as soon as something changes.

## Test results

Measured on a PS Vita:

| | 0.1 | 0.3 | 0.5 |
|---|---|---|---|
| Circuit | Amazon, Desert | Amazon | Desert backward |
| Frame rate in a race | 42 to 47 fps | 59.9 fps | 58.9 fps |
| Loading a race | 2.3 to 3.0 s | 1.9 s | 3.5 s |
| Back to the menu | 1.2 to 1.5 s | 1.2 to 1.4 s | 1.2 s |

In version 0.5 the frame rate falls to 52 to 57 fps in a few heavy places. Versions 0.3 and 0.5 were measured with CapUnlocker.

Known problem: with version 0.4 the picture stopped once after a crash of the car, while the sound went on. The cause is not known. If it happens again, `ux0:data/SuperChix76/sc76.log` shows what the port was doing.

## Build

You need Python 3, [VitaSDK](https://vitasdk.org) in `tools/vitasdk/` and the files of your own CD in `original/disc/`. Run in the top folder:

```sh
python3 -m venv tools/venv
tools/venv/bin/pip install -r port/recompiler/requirements.txt

python3 scripts/iscab6.py original/disc/apps original/game

cd port
for m in d5use d5usex disw8r sc76; do
  ../tools/venv/bin/python generate_sc76.py --module $m --game ../original/game/_dir0 --out generated/$m
done
../tools/venv/bin/python build.py --release
```

The installer is `port/build/sc76.vpk`. How the port works, the tests and all measurements are in the [documents of 22 Dec 2026](https://github.com/mctery/superchix76-vita/tree/84edf0c/docs).

## Rights

The port is not made or endorsed by the makers of the game and is published without permission from the rights holder. The game's licence does not allow redistribution. The installer contains the game's code, translated, and some of its artwork, but none of the game files. Do not share the game files, the CD image, or an installer built with them.

## Credits

| Used for | Project |
|---|---|
| Recompiler, Windows runtime | [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun (MIT, [licence](port/LICENSE.ug1vita)) |
| Reading Windows programs | pefile ([licence](port/recompiler/disasm/LICENSE.pefile)) |
| JPEG pictures | [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) ([licence](port/src/third_party/jpeg/LICENSE.md)) |
| Font of messages | Aileron (CC0) |
| Tools | [VitaSDK](https://vitasdk.org), [Vita3K](https://vita3k.org), [Ghidra](https://ghidra-sre.org), capstone |

This software is based in part on the work of the Independent JPEG Group.
