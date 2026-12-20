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

The licence is in `original/disc/manual/license.htm` and `original/game/_dir0/license.txt`. It says "REDISTRIBUTION NOT PERMITTED", forbids modification and derivative works, and forbids reverse engineering except where the law allows it. The port was made without permission from the rights holder. Game files are not to be given to anyone. The installer under Releases, which contains translated code, and the pictures in `psvitaalive/media/` are public by the user's decision.

The licence names Small Rockets in the United Kingdom, which announced its closure in July 2012. The games made at Fiendish Games, a department of Criterion, were only licensed to Small Rockets. This is stated by [Wikipedia](https://en.wikipedia.org/wiki/Small_Rockets) and by a [former developer](https://aidley.com/projects/hunt-for-the-red-baron-resurrected/). Electronic Arts bought Criterion Software in 2004, so the rights are probably there. No document confirms this for SuperChix '76, and nobody has been contacted.

A demo is in `original/disc/demos/sr-chix-demo-v01.exe`. Its licence allows free copying of the unmodified file. It has not been unpacked, because it uses a different installer, and it is not confirmed that it belongs to this game.

## GitHub repository

The repository was private at first. The user made it public on purpose on 20 Dec 2026. The files under Releases contain translated game code and game artwork, so the rights holder could ask for them to be removed. Game files, the disc image, `port/generated/` and `analysis/decomp/` are not in git.

## PSVitaAlive store

The port is in the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store since 20 Dec 2026. The entry is `apps/superchix-76.json` there, made with the store's [App JSON Generator](https://vegettosan.github.io/PSVitaAlive/tools/app-generator/index.html). A copy is in `psvitaalive/`, with the author profile, the icon and the pictures.

- The game's licence forbids redistribution, and the store accepts only files and artwork the sender may share. There is no permission from the rights holder, and the request said so openly. The store may remove the entry later.
- The entry links only to the installer and this repository, not to game files. The copy in `psvitaalive/` differs in one point: the user added a Game Files link to archive.org there on 20 Dec 2026.
- The download link and the pictures work only while this repository is public.
- The store copies the installer of each version to archive.org by itself.

History: the idea was first rejected because of the licence. The user decided the same day to submit the entry ([pull request 233](https://github.com/VegettoSan/PSVitaAlive/pull/233) from the fork `mctery/PSVitaAlive`), withdrew it before any review and reopened it. The store's owner asked for the repository link, which was added, and accepted the request at 20:10. The icon and five pictures followed in [pull request 239](https://github.com/VegettoSan/PSVitaAlive/pull/239), open on 20 Dec 2026. Until it is accepted the store shows a placeholder. Keep the fork until it is closed.

### New releases

The store looks for new releases by itself and passes them on to everyone who has the port. So publish a release only after it has been played on a real Vita. From the store's `sync_release_updates.py`, it works only if:

- The release tag is a plain version number higher than the one in the entry, such as `v0.2` or `v0.1.1`. A tag such as `v0.1-build3` is ignored. A tag such as `v0.2-beta` is passed on after a week.
- The release has exactly one `.vpk` file.
- The entry has exactly one Download link named `VPK`.

Version 0.2 is ready in `releases/v0.2/`. To publish it, run this in the main folder:

```zsh
gh release create v0.2 releases/v0.2/SuperChix76.vpk releases/v0.2/sc76.elf releases/v0.2/SHA256SUMS.txt \
  --title "SuperChix '76 for PS Vita 0.2" --notes-file releases/v0.2/NOTES.md
```

The store does not change the description. With version 0.2, a third request has to replace the two sentences about the frame rate (42 to 47 fps, limit of 50): "Races run at a steady 40 frames per second."
