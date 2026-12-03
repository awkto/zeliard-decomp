# tools/guide: the field guide

Builds a single self-contained HTML page, a player's guide to Zeliard, from **your own game
files**. The numbers come from the port's in-game legend model (`port/legend.c`, #149), so
the guide and the in-game legend agree. The pictures come from the port's own decoders and
renderer.

    make -C tools/guide guide                     # GAME=../../zeliard OUT=~/sessions/zeliard/guide
    make -C tools/guide guide GAME=/path/to/zeliard OUT=/somewhere/outside/the/repo

Needs a C compiler, GNU make and Python 3 with Pillow. SDL is not needed: the screenshots use
the headless build.

## Pieces

- `legend_dump.c` is the exporter. It compiles `port/legend.c` into itself so it can use the
  legend's tables of names, starting HP and hit rules. It links the rest of the port's core
  objects and writes `legend.json` with:
  - every table the legend reads
  - the legend's six pages
  - the cavern maps' doors and items (`mapview.c`)
  - the towns' doors and cave mouths
  - a damage table per boss, level and weapon (`legend_boss_hit`)

  It also writes PNGs: the status-screen icons (`itemp.grp`), every cavern enemy (its AI
  overlay's frame over its ENPn bank), the map pickups and every system map (`mapview_raster`).
- `build_guide.py` assembles the page:
  1. It runs the exporter into a scratch folder.
  2. It runs `port/zeliard --screenshot` headless for the town streets, each shop as you walk
     in and each boss room. For a boss it keeps the frame with the most of the boss on screen.
  3. It writes `OUT/zeliard-guide.html`, with every picture inside it as a palette PNG
     `data:` URI.

## Copyright

Everything this produces (the JSON, the PNGs and the HTML) is derived from the game's
copyrighted data. The script refuses an output or work folder inside the repository. Never
commit, push, package or publish its output.
