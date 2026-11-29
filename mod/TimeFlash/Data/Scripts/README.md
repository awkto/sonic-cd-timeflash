# Sonic CD scripts: not covered by the TimeFlash MIT license

The files in this folder (591 `.txt` RetroScript files) are the game scripts of **Sonic CD (2011)**.

- Sonic CD and its scripts are **© SEGA**. The scripts were written by **Christian "Taxman" Whitehead** for the Retro Engine.
- This text form was decompiled by **Rubberduckycooly / RSDKModding**:
  [RSDKv3-Script-Decompilation](https://github.com/RSDKModding/RSDKv3-Script-Decompilation), vendored here at commit `dad641a`.
  That repository has no license.
- **27** of the files were modified by TimeFlash (the time travel, play mode, act-end skip and save-slot changes). `git log` on
  this folder shows the changes; the first commit that adds it is the unmodified upstream copy.

These files are **not** covered by the MIT license in the repository's [LICENSE](../../../../LICENSE), including the TimeFlash
modifications in them. They are included only because the mod cannot work without them: the engine loads them in place of the
compiled scripts in your own `Data.rsdk` (`TxtScripts=true` in `mod.ini`). They contain no art, music or other game assets, and
they do nothing without your own legally obtained copy of the game.

Not affiliated with or endorsed by SEGA. Sonic the Hedgehog and Sonic CD are trademarks of SEGA. See [NOTICE.md](../../../../NOTICE.md).
