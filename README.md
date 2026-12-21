# SuperChix '76 on PS Vita

SuperChix '76 is a racing game for Windows from 2000 by Fiendish Games and Small Rockets. Pick one of eight drivers and one of eight American muscle cars, and race in the Amazon jungle, a desert, England and San Francisco at night. Win three Rally Race championships to open new circuits, or race one rival in Cop Chase while police cars try to slow you both down.

This port runs it natively on the PS Vita: the game's x86 code is translated to C++ ahead of time and compiled for the Vita, and a new renderer replaces the DirectX one. Nothing is emulated while you play. It is an unofficial fan port, made without permission from the rights holder. The game files are not included, and the installer contains translated game code and game artwork. See [docs/1-game.md](docs/1-game.md).

| | |
|---|---|
| ![The page where you choose a driver](docs/images/drivers.jpg) | ![A race on the Amazon track](docs/images/amazon.jpg) |
| ![A race in the desert](docs/images/desert.jpg) | ![A race in England](docs/images/england.jpg) |
| ![A race in San Francisco at night](docs/images/san-francisco.jpg) | ![Cop Chase](docs/images/cop-chase.jpg) |

Pictures of version 0.5 in Vita3K at 960x544, the size of the Vita's display.

## Install

You need a Vita with HENkaku or Enso, VitaShell, and an image of your own SuperChix '76 CD (`.cue` and `.bin`).

1. Install `SuperChix76.vpk` from [Releases](https://github.com/mctery/superchix76-vita/releases) with VitaShell. The port is also in the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store.
2. Copy the `.cue` and `.bin` of your CD to `ux0:/data/SuperChix76/`. Make the folder if it is not there. At the first start the port installs the game from them: 1,166 files, 23 MB, each compared with its SHA-256. If something is missing, the game says so on the screen.
3. Optional: install [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker). The port then uses the fourth CPU core as well.

## Test results

Version 0.5 was played on a Vita on 22 Dec 2026.

| Measured on the Vita | Version 0.1 | Version 0.3 | Version 0.5 |
|---|---|---|---|
| Frame rate in a race | 42 to 47 fps on average, 29.5 in the slowest second, at uneven intervals | 59.9 fps, at even intervals after the first 10 seconds | 58.9 fps on average: 59 to 60 in 17 of the 21 ten-second spans, 52 to 57 in the other four |
| Time of the game's thread for a picture | Up to 34 ms | 9 to 14 ms on average, up to 20, of 16.7 available | 15 to 18.6 ms in the heavy places, of 16.7 available |
| Loading a race | 2.3 to 3.0 seconds (about 12 before build 2) | 1.9 seconds | 3.5 seconds, because the race began before the game's files were read into memory. Version 0.4 took 2.1 to 2.9 seconds |
| Returning to the menu | 1.2 to 1.5 seconds (12.4 before build 2) | 1.2 to 1.4 seconds | 1.2 seconds |

Version 0.1 was measured on Amazon and Desert, version 0.3 on Amazon, and version 0.5 on Desert backward, which is heavier. Versions 0.3 and 0.5 ran with CapUnlocker. Details: [Tests and speed](docs/3-testing.md) and [Results on the Vita](docs/4-on-the-vita.md).

## Credits

The recompiler and the runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun (MIT, [licence](port/LICENSE.ug1vita)). JPEG files are decoded with [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) 2.1.5.1 ([licence](port/src/third_party/jpeg/LICENSE.md)): this software is based in part on the work of the Independent JPEG Group. Built with [VitaSDK](https://vitasdk.org) and tested with [Vita3K](https://vita3k.org).
