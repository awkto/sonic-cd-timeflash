# sonic-cd-timeflash

Experiments in **realtime / instant time travel** for Sonic CD (2011) on the RSDKv3 decompilation.
See [PLAN.md](PLAN.md). Issues live at gitlab.dnsif.ca/github/sonic-cd-timeflash.

```
tools/setup.sh /path/to/Data.rsdk   # your own copy of the game data; never committed
tools/run.sh 8 shots/smoke          # headless run under Xvfb -> shots/smoke-final.png + .log
RSDK_DUMP=1 tools/run.sh 3 shots/dump   # dump stage lists + global variables
```

## Credits / license
- Engine: [RSDKv3-Decompilation](https://github.com/RSDKModding/RSDKv3-Decompilation) by the RSDKModding team
  (Rubberduckycooly, RMGRich and contributors). Original RSDK by Christian "Taxman" Whitehead.
  Licensed under `engine/LICENSE.md`: non-commercial, Plus DLC disabled in any shared builds, no game assets.
- Scripts: [RSDKv3-Script-Decompilation](https://github.com/RSDKModding/RSDKv3-Script-Decompilation),
  original scripts by Christian Whitehead.
- This project is not affiliated with SEGA. You need your own copy of Sonic CD.
