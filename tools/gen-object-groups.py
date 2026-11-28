#!/usr/bin/env python3
"""Generate web/object-groups.json for the level map (#26): object type names -> map group. Names and categories only, no art.

Input: a names dump made with your own Data.rsdk (the engine appends "type name<TAB>script" for every script it compiles):
  for p in $(seq 0 4 76); do STAGE_POS=$p RSDK_MAP_TYPES=$PWD/shots/types.tsv tools/play.sh shots/tdump 5; done
and the mod's text scripts (mod/TimeFlash/Data/Scripts), which decide what an object is:
  enemies   = scripts that call Player_BadnikBreak (badniks), plus boss / Eggman / Metal Sonic parts
  breakable = scripts that break apart (BreakableWall, CrumbleLedge*, ...)
Everything not listed is a gimmick on the map (or "logic" if it draws nothing)."""
import json, pathlib, re, sys
root = pathlib.Path(__file__).resolve().parent.parent
dump = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else root / "shots/types.tsv")
scripts = root / "mod/TimeFlash/Data/Scripts"
pairs = set()
for line in dump.read_text().splitlines():
    if "\t" in line:
        n, s = line.split("\t", 1)
        pairs.add((n.strip(), s.strip()))
names = sorted({n for n, _ in pairs})

def text(s):
    p = scripts / s
    return p.read_text(errors="ignore") if p.exists() else ""

enemies, breakable = set(), set()
for n, s in pairs:
    if n in ("PlayerObject", "TailsObject"):
        continue
    t = text(s)
    if "Player_BadnikBreak" in t:
        enemies.add(n)
    if re.search(r"^(Boss|Eggman|EggMobile|MetalSonic)", n) and not re.search(r"Camera|Trigger|Barrier|Curtain|FloorControl|Setup", n):
        enemies.add(n)
    if re.search(r"Break|Crumble|Collapse|FloorRubble|FallingBlocks", n):
        breakable.add(n)
out = {
    "rings": [n for n in names if n in ("Ring", "SpecialRing")],
    "monitors": [n for n in names if n in ("Monitor", "BrokenMonitor")],
    "enemies": sorted(enemies),
    "springs": [n for n in names if re.search(r"Spring", n)],
    "timeposts": [n for n in names if n in ("PastPost", "FuturePost")],
    "machines": [n for n in names if n in ("Transporter", "MSProjector")],
    "breakable": sorted(breakable),
    "hidden": [n for n in names if re.search(r"^(HUD|TitleCard|StageSetup|PauseMenu|PaletteAnimation|TimeWarp|TimeWarpFix|WarpStar|WarpSonic|"
                                             r"DeathEvent|ActFinish|DebugMode|TouchControls|FadeMusic|FadeScreen|AttractMode|BGAnimation|BGEffects?|"
                                             r"BackgroundFX|BGSwapper|R\dSetup|ObjectScore|DustPuff|SmokePuff|Explosion|RingSparkle|LoseRing|"
                                             r"BlueShield|Invincibility|PlayerObject|TailsObject|BossCamera|VisibilityExtend|CountdownBubble|"
                                             r"PathSwap|TileSwapper|TileTrigger[HLV]|BoundaryAdjust|EffectTrigger|WaterTrigger|WaterLTrigger)$", n)],
}
p = root / "web/object-groups.json"
p.write_text(json.dumps(out, indent=1) + "\n")
print("wrote", p, {k: len(v) for k, v in out.items()}, "of", len(names), "names")
