# Roadmap

Canonical copy: https://gitlab.dnsif.ca/github/zeliard-decomp/-/issues/11 (tracking epic).

Tracking epic for all remaining work. Written to be executable without prior session context. Read this top-to-bottom before starting any sub-issue.

## Ground rules

- Repo: https://github.com/awkto/zeliard-decomp (tools + docs ONLY). Original game files (\`zeliard/\`), extracted resources (\`extracted/\`), and disassembly (\`disasm/\`) are **gitignored on purpose** (copyrighted/derived) — never commit or push them.
- Working dir: \`~/git/decomp-zel\` on the maintainer's machine. Game files in \`zeliard/\`.
- Track findings here: close sub-issues with implementation notes; file new issues for new discoveries.
- **Read \`docs/ARCHITECTURE.md\` first.** It has the boot chain, memory map, kernel service table, compression spec, and overlay model. \`docs/RESOURCES.md\` maps 167/194 resources to original filenames.

## Established facts you need (condensed)

- All code shares one 64 KB segment BASE: kernel STICK.BIN @0100 (service vectors: \`call [cs:0x10C]\` load-resource with AL=mode 0-6; see ARCHITECTURE.md), video driver GM*.BIN @2000, renderer overlays (gd/gt/gf*.bin) @3000, engine overlays @6000 (opdemo/town/fight/enddemo), shop overlays @A000, state page @FF00. Data arena = separate segment at \`[cs:0xFF2C]\`.
- Regenerate everything: \`python3 tools/sarex.py extracted && python3 tools/sardec.py extracted && tools/disasm.sh\`.
- Ghidra 11.3.2 is installed persistently at `~/opt/ghidra_11.3.2_PUBLIC` (override with `$GHIDRA_HOME`; re-download from github NationalSecurityAgency/ghidra release `Ghidra_11.3.2_build` if missing — Java 21 works). Decompile any binary/overlay with the wrapper:
  `tools/ghidra.sh BIN SEG:OFF OUT.c [SEEDS]` → e.g. `tools/ghidra.sh extracted/ZELRES2/006_data.bin 0000:3000 /tmp/gfmcga.c` (renderers @3000, GM*.BIN @2000, slot-A overlays @6000, slot-B @A000; overlay-style images whose first word is the end of a vector table are seeded automatically). Binaries without such a table need explicit SEEDS: STICK.BIN = `0x100,0x103,0x106,0x109,table:0x10C:11`. Output has one `/* ===== name @ addr ===== */` block per function.
- Maps (SOLVED, Sprint 3): `.mdt` = header of BASE-absolute pointers + column-major RLE tile stream (64 rows/column, values = cell index into MPPx.GRP, 0x40+ = DCHR.GRP fixtures, bit 7 = sprite object). `tools/mdt2png.py --all OUT` renders every cavern. fight.bin keeps a 36×64 ring at E000 and the level record at `[C000]` selects tileset/AI/enemy bank/music.
- Sprite pixels (SOLVED, Sprint 1): a 48-byte cell as stored is PC-88 style 16×8, 3 bitplanes (8 rows × 3 big-endian words A,B,C; v=C<<2|B<<1|A). Video service [0x2044] is NOT a palette upload — it packs adjacent pixel pairs into 6-bit values (left<<3|right) so the cell becomes 8×8 with 64 colours; gfmcga blits those as VGA indices (0 = transparent). The 64-entry DAC is built by GAME.BIN @A41B as BASE[left]+BASE[right] (8 base colours @A456). `tools/palette.py` reproduces it (verified pixel-exact vs DOSBox); `tools/cellsheet.py FILE OUT.png --skip OFF` renders any bank. `.grp` files are containers — the bank offset comes from the header (Sprint 2).
- Ground truth: \`tools/run_dosbox.sh /tmp/zzz "10 20 30"\` runs the real game (Xvfb+DOSBox) and screenshots at those seconds. Use it to verify every rendering hypothesis. **docs/DOSBOX_RECIPE.md** has verified `KEYS=` timelines: intro skip (3 Returns) and entering cavern 1 (~54 s) — use them for any in-cavern check.

## Phase 1 — finish asset pipeline (issues #7, #8, #9)

1. ~~**Pin the palette (#7).**~~ DONE (#13): `tools/palette.py`, documented in ARCHITECTURE.md. The intro/ending renderer (gdmcga @425E) uses a separate 256-entry palette scheme — decode when the title/ending art is needed.
2. **Metasprite assembly (#7).** sword.grp layout: header words + offset table + tile maps (0xFF = empty) referencing cell indices. Write \`tools/grp2png.py\` that: parses container, extracts cell bank + maps, composites full sprites. Verify against screenshots (title logo ttl1-3.grp, shop portraits king.grp etc.).
3. ~~**Maps (#9).**~~ DONE (#15): `tools/mdt2png.py` renders all 31 cavern maps (column-major RLE, 64 rows, MPP1-B tile banks + DCHR fixtures, object table); format in ARCHITECTURE.md "Maps". Town maps decoded in Sprint 6 (docs/TOWN.md, `mdt2png.py --town`).
4. ~~**Music (#8).**~~ DONE (#22): `tools/msd2mid.py` (all 17 scores × AdLib/Tandy/MT-32 arrangements → MIDI, loop detection), `docs/MUSIC.md` (INT 60h API, score format, tick/tempo = 118.35 Hz·(256−T)/256), `src/music_std.c`, `src/music_adlib.c`.

## Phase 2 — decompile game logic (issue #6)

Priority order (each: Ghidra dump → hand-clean to readable C in a new \`src/\` tree, one file per overlay; keep function addresses in comments):
1. ~~STICK.BIN kernel (~4 KB).~~ DONE (#16): `src/kernel.c` + `docs/SERVICES.md` (11 vectors 0x10C-0x120, [0x10C] modes, INT 8/9, FF-page vars); video drivers: `docs/VIDEO_DRIVERS.md` (35 slots 0x2000-0x2044, 5-driver equivalence table) + `src/video_mcga.c`.
2. ~~fight.bin (16 KB).~~ DONE (#17): `src/fight.c` (108 routines), `docs/FIGHT.md` (frame model 236.7 Hz/4×FF33 ticks, cell-granular physics, sword shapes, damage formulas, 16-byte enemy record, AI overlay vectors), `docs/STATE_PAGE.md` (FF00 page + player record 0049-00E8). Static only — DOSBox cross-check pending #19.
3. ~~town.bin + 8 *pro.bin shop overlays.~~ DONE (#20): `src/town.c`, `src/shops.c`, `docs/TOWN.md` (town .mdt header, dialogue opcodes, every shop's price/effect table, `NAME.USR` save = raw 256 bytes of BASE:0000, town↔cavern handoff); town maps + *pat/mman/cman graphics decoded, `mdt2png.py --town`.
4. ~~eai1-8.bin + 11 boss AIs.~~ DONE (#21): `src/ai/` (ai_common.h ABI, eai1-8.c, 11 boss_*.c), `docs/ENEMIES.md` (per-cavern HP/contact/EXP/drop tables + patterns, boss phases). Ghidra mis-decodes DRGN/AKMA/MAO1 (header as code) — those were done from ndisasm.
5. select.bin (status screen + potion effects) — DONE (#26): `src/select.c`, `docs/TOWN.md` §12 (both entry vectors, the four windows, the three rows, the eight potion effects, the INVENTORY window); ported in `port/status.c` and verified pixel-exact against `docs/screenshots/menu.png`. mole.bin also decoded (Sprint 17): it is the **boot-time screen painter**, not a cutscene — GAME.BIN far-calls it once to draw the stone frames, the strip above the playfield and the grey HUD panel; RLE + mode-4 blitter reimplemented in `port/`.  opdemo/enddemo/rokademo also DONE (#29): `src/opdemo.c`, `src/enddemo.c`, `src/rokademo.c`, `docs/CUTSCENES.md`, and the gd art format + 16-entry palette decoded (`tools/grp2png.py` renders all 31 intro/ending resources). **Phase 2 is complete — every code module in the game is decompiled.**

Method per overlay: run ghidra_dump_c.py, then rename functions/globals against known anchors (service vectors, FF00 state page, request blocks with embedded filenames). Cross-check behavior in DOSBox.

## Phase 3 — SDL port scaffold

1. ~~\`port/\` C project.~~ DONE (#23): C11 + SDL2 (headless fallback), reads ZELRES*.SAR directly (sar.c ports sarex/sardec), `make` / `make test` (103 physics checks) / `make verify` (100% playfield match vs docs/screenshots/cavern.png). See port/README.md.
2. ~~Implement in order: map render + scroll → movement/collision → sprites → combat → shops/save → music.~~ ALL DONE.
3. Milestone gates: ~~(a) walk cavern 1 with correct collision~~ (#23); ~~(b) kill an enemy with correct damage~~ (#24); ~~(c) full cavern 1 + town loop~~ (#25); ~~(d) caverns + bosses~~ (#26: all 11 boss overlays, 8 shops, status screen, saves); ~~(e) audio~~ (#27: own OPL2 core; all 51 score streams match tools/msd2mid.py).
4. Also done beyond the original plan: the intro/title/ending cutscenes (#30), so `./zeliard` boots like the real game; and an autonomous playthrough (`make playthrough`) that walks caverns 1-3 and their bosses with no assisted legs (#28, #31).

**Where the port stands:** `make test` = 2525 assertions in 13 binaries; `make verify` = 235 pixel comparisons against the DOSBox captures, **all at 100%**, eight of them whole-screen 320×200; `make playthrough` = two autonomous routes.

Play-test fixes since the roadmap closed: #35 (the sword was never drawn), #36 (cavern coins paid gold, not almas), #37 (music started before the intro), #38 (a town lost its backdrop at an edge exit), #39 (the treasure-box prize was one place out and two of its seven outcomes unreachable), #40 (the autopilot entered the castle at the death return), and #41 — **`ai_step`'s carry is the refusal, not the move**, so every ground enemy from cavern 2 on returned before acting and the caverns were full of statues.

## Phase 4 — polish/stretch

- ~~Save-game compatibility with the DOS version.~~ DONE: `NAME.USR` is a raw 256-byte image of BASE:0000 (kenjpro `A862`), and a save written by `port/` **loads in the real game** under DOSBox via F7 Restore — see docs/DOSBOX_RECIPE.md §9.
- ~~EGA/CGA/HGC/Tandy render modes in the port.~~ DONE (#32): `--video`, each mode a pure function of the engine's PC-88 pair buffer; ten per-mode DOSBox captures, every cavern box pixel-exact in all five modes.
- ~~CI.~~ DONE (#33): `.github/workflows/ci.yml` builds both flavours and runs `make test` (which no longer needs game files); data-dependent targets are gated.

**All four phases are complete.** The engine is finished; what is left is fidelity gaps and the things that stand between a finished engine and a game somebody else can run.

## Phase 5 — from finished engine to shippable game

Four workstreams, filed after a review of the completed roadmap (#42-#45).  None of them
touch the verified renderer: `make verify` renders headlessly through `video_to_rgb` and
never goes near the SDL presentation path, so presentation work cannot cost fidelity.

- **#34 — fidelity gaps.** The town's per-driver 2 bpp colour tables (`gt*.bin`), the MT-32
  audio back end (the Tandy / PCjr one is in: `--tandy`), `ttl2.grp`'s ornament assembly, the cutscenes in the non-MCGA
  video modes, and ground truth for the caverns and bosses no town door reaches.  The
  largest item, and the only one that needs more work on the *original*.
- **#42 — the player-facing shell.** No fullscreen or window resizing, no gamepad, keys are
  hard-coded, **Esc quits outright where the original pauses**, F7 restore exists only as a
  command-line flag, and there is no config file or first-run story.  This is what separates
  "runs" from "ships".
- **#43 — presentation.** ~~Every mode was shown square-pixel at 16:10~~ DONE: `video.c`
  carries a per-mode display aspect (all six drivers drew for a 4:3 monitor, so none of
  these framebuffers is square-pixel), `main.c` presents at it, `--aspect 1:1` opts out for
  pixel-peeping, and `test_video.c` asserts the six shapes.  Sharp-bilinear scaling landed
  with fullscreen, as #53's `present.c` (integer / sharp-bilinear / smooth, F3).
- **#44 — other platforms.** The C itself is portable — no POSIX headers in shipping code,
  binary `fopen` modes, byte-wise little-endian reads, no packed structs or struct-punning,
  no VLAs or GNU extensions.  The work is shells and build scaffolding: Windows/mingw, macOS
  (incl. Apple Silicon) and Steam Deck are roughly a day each; MSVC wants CMake; Emscripten
  needs ASYNCIFY or an inverted frame loop; Android is 2-4 weeks reusing the Gradle/NDK
  scaffold that already exists in the `zeliard-android` sibling.  Note that neither
  `zeliard-wasm` nor `zeliard-android` contains any of this port today — both wrap the
  **original DOS binaries** (js-dos and DOSBox-X respectively).
- **#45 — hardening and housekeeping.** DONE: an MIT LICENSE + NOTICE (the game data stays
  user-supplied); `make SAN=1 test` runs the whole suite under ASan+UBSan **leak-clean**
  (`shell_free()` tears down what `shell_init` and the bank loads acquire — Emscripten and
  Android, #44, do not just exit); libFuzzer harnesses (`make fuzz`) cover `sar_decompress`,
  `map_parse` and the `.grp`/loader walkers, and the three out-of-bounds walks they found
  are fixed; CI runs the sanitizer suite and a fuzz smoke; and the assertion counts below
  are now checked by `make test` itself (tools/check_counts.sh), so they cannot silently
  drift again.

## Sub-issue index

~~#5 kernel/video vector naming~~ (done, #16), #6 Ghidra decompilation (Phase 2), #7 graphics (Phase 1.1-1.2), #8 music (Phase 1.4), #9 maps (Phase 1.3). File new issues per port milestone when Phase 3 starts.
