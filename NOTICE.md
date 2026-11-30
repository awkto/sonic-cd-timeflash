# Notices, licenses and credits

TimeFlash is an unofficial, non-commercial fan mod for Sonic CD (2011).
**Not affiliated with or endorsed by SEGA. Sonic the Hedgehog and Sonic CD are trademarks of SEGA.**

This repository contains no Sonic CD game data (`Data.rsdk`, music, videos, graphics). To play you need your own, legally obtained
copy of Sonic CD (2011); every build reads the data from your copy at runtime and nothing is extracted or redistributed.

## Parts of this repository and their licenses

| Part | License | Notes |
|---|---|---|
| TimeFlash's own code and docs: `android/`, `web/`, `tools/`, `tests/`, `.github/`, `mod/TimeFlash/mod.ini`, `mod/TimeFlash/Data/Game/Game.xml`, `mod/TimeFlash/Data/SoundFX/` (TimeFlash's own jump sounds, synthesized by `tools/gen-jump.py`, no sampled audio), `README.md`, `NOTICE.md`, `docs/` | MIT, see [LICENSE](LICENSE) | Copyright (c) 2026 awkto |
| `engine/` (the RSDKv3 decompilation, with the TimeFlash engine changes) | RSDKv3/v4 Decompilation Source Code License v2, see [engine/LICENSE.md](engine/LICENSE.md) | non-commercial use only, credit the original authors, no game assets, DLC (Plus) code disabled in shared builds |
| `mod/TimeFlash/Data/Scripts/` (591 Sonic CD game scripts, 27 of them modified by TimeFlash) | **not** covered by the MIT license | © SEGA; see [the notice in that folder](mod/TimeFlash/Data/Scripts/README.md) |
| `engine/dependencies/all/tinyxml2/` | zlib license (`LICENSE.txt` there) | TinyXML-2 by Lee Thomason |
| `engine/dependencies/all/theoraplay/` | zlib license (`LICENSE.txt` there) | TheoraPlay by Ryan C. Gordon |
| `engine/dependencies/all/stb/stb_truetype.h` | MIT or public domain (end of the file) | stb_truetype by Sean Barrett |
| `engine/dependencies/all/inter/` | SIL Open Font License 1.1 (`OFL.txt` there) | Inter by Rasmus Andersson / The Inter Project Authors, subset to Latin-1 |
| SDL 2 (fetched at build time, not in the repo) | zlib license | Sam Lantinga and contributors |
| libogg, libvorbis, libtheora (fetched at build time, not in the repo) | BSD 3-clause | Xiph.Org Foundation |
| webm-muxer (web page recording only, loaded from a CDN when recording starts, not in the repo or the builds) | MIT | Vanilagy |

The license texts of everything that ends up in a build are collected in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt),
which is shipped inside the Linux / Windows packages, the web build and the Android APK.

## Builds

All builds made and shared by this project are **non-commercial** and have the **Plus DLC code disabled**
(`-DRETRO_DISABLE_PLUS=ON`), as the decompilation license requires. If you share your own build, do the same, credit the authors
below, and never include game data.

## Credits

- **SEGA**: Sonic CD. All game content belongs to SEGA.
- **Christian "Taxman" Whitehead**: the Retro Engine and the 2011 remaster of Sonic CD, including its game scripts.
- **Rubberduckycooly and st×tic**: the [RSDKv3 decompilation](https://github.com/RSDKModding/RSDKv3-Decompilation) that the engine in
  `engine/` is based on, with RMGRich and the other RSDKModding contributors.
- **RSDKModding**: the [Sonic CD script decompilation](https://github.com/RSDKModding/RSDKv3-Script-Decompilation) that the mod's
  scripts come from, the RetroScript Handbook (`RetroScript Handbook v3.pdf` in that repository) and the
  [RSDK Modding Wiki](https://github.com/RSDKModding/RSDK-Modding-Wiki/tree/master/docs/RSDKv3/RetroScript), the documentation of
  the script language.
- **TheStoneBanana**: the gameplay warp rules in Classic mode (the dash-only trigger and the shorter run time) follow
  **Sonic CD Restored** (GameBanana 534792), and the power-up carry-over idea comes from the **Time Travel Overhaul** by the same
  author. No files were taken from either.
- **some100**: the web build follows the idea of the upstream web-build pull request RSDKModding/RSDKv3-Decompilation#197; the code
  here was written for TimeFlash.
- **Sean Barrett** (stb_truetype), **Lee Thomason** (TinyXML-2), **Ryan C. Gordon** (TheoraPlay), **Sam Lantinga and the SDL
  contributors** (SDL 2), the **Xiph.Org Foundation** (Ogg, Vorbis, Theora), **Rasmus Andersson** (Inter font).
