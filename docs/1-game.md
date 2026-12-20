# The game, its files and its licence

## Files

SuperChix '76 was made by Fiendish Games and published by Small Rockets in 2000. No other Vita port was found.

Both archives in `original/archives/` come from oldgamesdownload.com. They do not prove a right to use the game.

- `SuperChix_76_Win_ROM_EN.zip` is the retail CD image with one data track and five music tracks. The port is based on it. It was first run unmodified under Wine: without a disc the game asks for the CD, and with the image mounted it reaches the main menu without asking for a key.
- `SuperChix_76_Win_R_EN.zip` is the online edition, an older build from April 2000. It runs as a demo until a purchased key is entered, as `Minisite/full_version.htm` says. It has all tracks and cars but no CD music. It is unpacked in `original/rip/`. Its `did3d.dll` is identical to the one on the CD.

The installer on the CD holds 1,246 files. All of them are unpacked in `original/game/` with correct MD5 sums. A first attempt found only 1,211 because the script skipped files stored as links, and races would not start without them.

## Analysis

| Subject | Findings |
|---|---|
| Program | `HotChix2.exe`, about 705 KB of code, Visual C++ 6, not packed. The engine is "Engine6" by Driver-Inter Ltd. See [codemap.txt](../analysis/codemap.txt) |
| Graphics | `did3d.dll` exports 32 functions and uses Direct3D from the DirectX 6 period. The game does all 3D calculation itself and passes triangles in screen coordinates |
| Other libraries | `d5use.dll` reads JPEG files, `d5usex.dll` checks the disc and plays CD music, `disw8R.dll` is an 8-bit renderer used for car shadow textures. The game loads every `di*.dll` in its folder as a renderer |
| Disc check | Looks for a drive without free space and opens `apps/this.asc`, which must be readable and not writable. The CD edition uses no key |
| Floating point | The tyre friction code at `0x4463b0` needs the x87 unit in single precision (24 bits), which Direct3D sets on a PC. With double precision it produces NaN and the game crashes in mid race |
| Game state | Variable at `0x4db274`: 5 menu, 6 to 0xb loading, 0xd start lights, 0xf race, 0x12 replay, 0x13 and 0x19 finish, 0x14 leaving the track, 0x16 pause menu |
| CD music | Menu track 2, Amazon 3, Desert 4, England 5, Frisco 6 (`musicmap.ini`) |
| Saves | `gameprgs.bin` holds progress and `hcgs.ini` the options. The original writes them only on Exit. The port calls the game's own save functions (`0x418d60`, `0x410130`) as soon as something changes |
| Championships | Three of three races each. The highest total score unlocks the next one. First: Amazon both ways, Desert forward. Second: Desert backward, England both ways. Third: Amazon backward, Frisco both ways |

## Licence

The licence is in `original/disc/manual/license.htm` and `original/game/_dir0/license.txt`. It says "REDISTRIBUTION NOT PERMITTED", forbids modification and derivative works, and forbids reverse engineering except where the law allows it. The port was made without permission from the rights holder. It is for personal use, and neither game files nor translated code are to be given to anyone.

The licence names Small Rockets in the United Kingdom, which announced its closure in July 2012. The games made at Fiendish Games, a department of Criterion, were only licensed to Small Rockets. This is stated by [Wikipedia](https://en.wikipedia.org/wiki/Small_Rockets) and by a [former developer](https://aidley.com/projects/hunt-for-the-red-baron-resurrected/). Electronic Arts bought Criterion Software in 2004, so the rights are probably there. No document confirms this for SuperChix '76, and nobody has been contacted.

A demo is in `original/disc/demos/sr-chix-demo-v01.exe`. Its licence allows free copying of the unmodified file. It has not been unpacked, because it uses a different installer, and it is not confirmed that it belongs to this game.

## GitHub repository

The repository must stay private and should have no other members, because the files under Releases contain translated game code and game artwork. Game files, the disc image, `port/generated/` and `analysis/decomp/` are not in git.

## PSVitaAlive store

Listing the port in the store was considered on 20 Dec 2026 and rejected.

- The [App JSON Generator](https://vegettosan.github.io/PSVitaAlive/tools/app-generator/index.html) makes a file for a pull request to the store's public catalogue. The entry needs a download link that works for everyone.
- That would be redistribution, which the game's licence forbids. The store's rules also forbid third-party files and artwork without permission.
- A private catalogue is not possible. The Vita app reads one fixed address on GitHub.

Permission from the rights holder would change this. The user asked about the store again on 20 Dec 2026 and chose not to pursue permission, so nothing was submitted.
