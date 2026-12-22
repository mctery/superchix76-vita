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

The licence is in `original/disc/manual/license.htm` and `original/game/_dir0/license.txt`. It says "REDISTRIBUTION NOT PERMITTED", forbids modification and derivative works, and forbids reverse engineering except where the law allows it. The port was made without permission from the rights holder. Game files are not to be given to anyone. An installer with the game inside (`build.py --game-files`, since test build 6 of version 0.3) is for the owner's own Vita only: it is not in git, not under Releases and not in the store. The installer under Releases, which contains translated code, and the pictures in `psvitaalive/media/` are public by the user's decision.

The licence names Small Rockets in the United Kingdom, which announced its closure in July 2012. The games made at Fiendish Games, a department of Criterion, were only licensed to Small Rockets. This is stated by [Wikipedia](https://en.wikipedia.org/wiki/Small_Rockets) and by a [former developer](https://aidley.com/projects/hunt-for-the-red-baron-resurrected/). Electronic Arts bought Criterion Software in 2004, so the rights are probably there. No document confirms this for SuperChix '76, and nobody has been contacted.

A demo is in `original/disc/demos/sr-chix-demo-v01.exe`. Its licence allows free copying of the unmodified file. It has not been unpacked, because it uses a different installer, and it is not confirmed that it belongs to this game.

## GitHub repository

The repository was private at first. The user made it public on purpose on 20 Dec 2026. The files under Releases contain translated game code and game artwork, so the rights holder could ask for them to be removed. Game files, the disc image, `port/generated/` and `analysis/decomp/` are not in git.

## PSVitaAlive store

The port is in the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store since 20 Dec 2026. The entry is `apps/superchix-76.json` there, made with the store's [App JSON Generator](https://vegettosan.github.io/PSVitaAlive/tools/app-generator/index.html). A copy is in `psvitaalive/`, with the author profile, the icon and the pictures.

- The game's licence forbids redistribution, and the store accepts only files and artwork the sender may share. There is no permission from the rights holder, and the request said so openly. The store may remove the entry later.
- The entry links only to the installer and this repository, not to game files. The user had added a Game Files link to archive.org to the copy in `psvitaalive/` on 20 Dec 2026. A review of the entry took it out again on 21 Dec 2026: the licence forbids passing the game files on, and the store accepts only files the sender may share. On 22 Dec 2026 archive.org showed that item as no longer available: its page says so and its metadata marks it dark, with no reason given. The store has since pointed the download link at its own copy of the installer on archive.org, identical to the release `v0.1-build2`, and the copy here followed it. On 21 Dec 2026 the user had the copy set to version 0.4 ahead of its release: version, size, the download link of a release `v0.4` that is not published yet, and requirements that ask only for the CD image. The store still showed 0.1 then. The same review found the Title ID equal to the installer's, the size equal to the release, every link and picture answering, the icon at 128x128 and the pictures at 960x544, and the author profile equal to the store's.
- The download link and the pictures work only while this repository is public.
- The store copies the installer of each version to archive.org by itself.
- On 22 Dec 2026 the short and long description, the requirements and the pictures of the copy in `psvitaalive/` were made to match README.md. The pictures are five of the six of version 0.5 in `docs/images/`: the store takes at most five, so the Amazon race is left out (the jungle is in the Cop Chase picture). The same day, at the user's word, version, size and download link were set to release `v0.5`, which stays a pre-release on GitHub, and the Game Files link was taken out: the copy, like the store's entry, links only to the installer and this repository. Nothing was sent to the store, which still shows version 0.4 with its old descriptions, requirements and pictures (`psvitaalive/media/`).

History: the idea was first rejected because of the licence. The user decided the same day to submit the entry ([pull request 233](https://github.com/VegettoSan/PSVitaAlive/pull/233) from the fork `mctery/PSVitaAlive`), withdrew it before any review and reopened it. The store's owner asked for the repository link, which was added, and accepted the request at 20:10. The icon and five pictures followed in [pull request 239](https://github.com/VegettoSan/PSVitaAlive/pull/239), accepted at 23:34 the same day. The third request, [pull request 246](https://github.com/VegettoSan/PSVitaAlive/pull/246), followed on 21 Dec 2026 (below); the user closed it the same day without a merge.

### New releases

The store looks for new releases by itself and passes them on to everyone who has the port. So publish a release only after it has been played on a real Vita. From the store's `sync_release_updates.py`, it works only if:

- The release tag is a plain version number higher than the one in the entry, such as `v0.2` or `v0.1.1`. A tag such as `v0.1-build3` is ignored. A tag such as `v0.2-beta` is passed on after a week.
- The release has exactly one `.vpk` file.
- The entry has exactly one Download link named `VPK`.
- The store's monitor takes the newest release on GitHub that is not a draft. The Latest flag does not matter. A release marked as a pre-release is passed on a week after it was published, or at once if the full release before it is more than a week older. A draft is never seen.

Version 0.2 was not published. Version 0.3 was published on 21 Dec 2026 at the user's word, from `releases/v0.3/`: the installer of test build 6, without the game. It behaves as test build 4, which was played on the Vita, apart from more lines in the log and the reading of game files from an installer that has them. Version 0.4, which installs the game from the CD image, followed the same day from `releases/v0.4/` (test build 1 of 0.4, played on the Vita), in the same way. Version 0.3 was published with this command in the main folder:

```zsh
gh release create v0.3 releases/v0.3/SuperChix76.vpk releases/v0.3/sc76.elf releases/v0.3/SHA256SUMS.txt \
  --title "SuperChix '76 for PS Vita 0.3" --notes-file releases/v0.3/NOTES.md
```

Version 0.5 was published on 22 Dec 2026 at the user's word from `releases/v0.5/` (test build 1 of 0.5, played on the Vita), with `--prerelease`, because the user did not want it in the store yet. Version 0.4 stays the latest release. The store passes the pre-release on by itself a week after it was published, so from 29 Dec 2026. To pass it on sooner, make it a full release: `gh release edit v0.5 --prerelease=false --latest`. To keep it out longer, make it a draft before then: `gh release edit v0.5 --draft`, which hides it from everyone else too.

The store does not change the description. On 21 Dec 2026 the user had the long description in `psvitaalive/apps/superchix-76.json` cut to four sentences about the game, without the frame rate. At the user's word it went to the store the same day in [pull request 246](https://github.com/VegettoSan/PSVitaAlive/pull/246) (branch `superchix-76-description` of the fork, brought up to date with the store first). The request changes only `ld` in `apps/superchix-76.json`. The store's App JSON Generator accepts the file as it is and gives it back unchanged, and `validate_catalog_ci.py` passes, on the computer and in the store's check on GitHub. The user closed the request at 15:06 the same day, before any review, so the store keeps the long description of version 0.1. With version 0.3 that description still gives the frame rate of version 0.1 (42 to 47 fps, limit of 50).
