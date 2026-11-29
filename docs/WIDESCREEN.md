# Widescreen mode: design study (issue #126)

Status: steps 0-5 and the render half of 6 are implemented (section 8: the 16:10 view of the whole ring, `--wide` /
`W` / `wide=`, 8.1: the two zoom-out levels of `Z`, 8.2: the ring's width as a runtime value, 8.3: that value
settable per map, and 8.4: the wide view runs the wide simulation, a 70-column ring whose view is the 62-column
zoom-out 2 picture, all of it live); steps 7-9 (boss-room polish, aggro scaling, settings / touch / web texture)
are not.  The study's citations are to `main` at 7ecb412.
`port/x.c:N` is the port; four-digit hex addresses are fight.bin (`disasm/overlays/fight.asm`)
unless a file is named (gfmcga = `disasm/overlays/gfmcga.asm`).

The ask: an opt-in mode that shows more cavern columns and widens the enemy activity window to
match, so the extra width is live.  It changes gameplay, so it is off by default and outside the
oracle checks.  With it off, everything must stay byte-identical.

## 0. Summary

* The sim already has a wider-than-screen world: the **ring** is 36 columns, the screen shows 28 of
  them (ring cols 4..31) and enemies already exist, move, shoot and collide in all 36.  The 4 spare
  columns each side are exactly the margin a wide view wants.
* A **16:10** picture at the original scale and with the original 48 px stone sides is 36 playfield
  columns, which is the current ring.  That is a presentation-only first tier with no sim change.
* Anything wider (16:9 = 41..42 columns) needs the ring itself wider.  The ring stride `RING_W` is a
  compile-time constant in ~120 places, the hero's ring column 0x11 and the edge columns
  (1, 2, 3, 0x1F, 0x20, 0x21, 0x22, 0x23) are baked into the AI overlays.  This is a mechanical
  but large refactor: make them functions of one runtime width, equal to today's constants when off.
* Horizontal AI ranges are mostly hero-relative already; only ring *presence* and the edge rules are
  absolute.  So "live extra space" is mostly free once the ring is wider.  Aggro ranges stay as they
  are (a separate, optional tuning knob).
* Boss rooms: keep the original 28-column arena, centred and pillarboxed (section 3).
* Not a risk, contrary to the brief: `FF08` is a boss-door distance cue, not a window test (2.7).

## 1. The window

| Thing | Value | Source |
|---|---|---|
| Screen | 28 x 19 cells (`SCREEN_COLS`, `SCREEN_ROWS`); row 19 is under the HUD, so 18 are visible (`PF_H` 144) | `physics.h:13-14`, `render.h:13-15` |
| Playfield pixels | x 48..271, y 14..157 in the 320x200 frame; `PF_X` 48, `PF_Y` 14, `PF_W` = 28*8 = 224 | `render.h:11-13`, VIDEO_DRIVERS.md `vid_clear_playfield` |
| Ring | 36 x 64 cells, row-major, stride 36, `RING_SIZE` 2304, at `E000`; ring row == map row; rows wrap mod 64 | `physics.h:10-12`, FIGHT.md section 2 |
| Window into the ring | `win = (scroll_row & 0x3F) * 36` (`FF31`, set at `6CE0`); screen col `sc` is ring col `sc + 4` | `physics.c:17,23`, `FIGHT.md:40` |
| Margin | ring cols 0..3 and 32..35, 4 each side, always filled from the map | `ring_fill` `physics.c:88-99` (6C98) |
| Horizontal scroll | `scroll_col` (`[80]`) is the map column in ring col 0.  `scroll_left` shifts the ring by one byte (`memmove`) and refills col 0 (66F8); `scroll_right` refills col 0x23 *after* bumping `[80]` (68A0).  Whole-cell steps only | `physics.c:114-137` |
| Hero pin | `hero_scr_col` = 12 (`0x0C`), set at map entry (`physics.c:1206,1221,1369`) and restored every frame outside boss rooms by `6FF9`: `if (hero_scr_col != 12) { try_move_left; hero_scr_col++ }`.  He is a 3x3 sprite at screen cols 12..14, body column 13 = **ring col 17 (0x11)**.  In boss rooms the target is `boss.cam_col` (5..12 per boss) instead (`6FD3`) | `physics.c:937-939`, `boss.c:68` |
| Hero ring cell | `hero_cell = win + row*36 + hero_scr_col + 4` (6DB1) | `physics.c:18` |

So the hero has 12 columns of screen to his left and 13 to his right; in the ring, 16 and 17
(including the margins).  Every hero-relative AI constant uses ring col 0x11 (section 2.1 row 4).

The screen "shadow" (`E900`, 28x19) is a render-only artefact; the port emulates only its sprite
overlap rule (`render.c:266-352`, an `ff[]` array of stride `SCREEN_COLS`) and has no shadow.

## 2. Activity: every place a position is tested against the window or the ring

Legend for risk: **0** nothing to do, **1** trivial, **2** moderate (needs care or a test),
**3** high (gameplay-visible or touching a fidelity-critical quirk).

### 2.1 Who exists and acts (enemies, `enemy.c`)

| # | What | Where | Test | Widening | Risk |
|---|---|---|---|---|---|
| 1 | The per-frame pass.  A record is *active* iff its map col maps into the ring; otherwise it is skipped entirely, keeps its `col`/`row` and just sleeps (`rcol = 0xFF`).  There is no despawn: leaving the ring is "dormant", not removal | `enemies_update` `enemy.c:446-480` (8D19); `ai_map_col_to_ring` `ai.c:36-43` (96A1: `d = col - scroll_col`, wrap, `d >= 36` is off) | `d >= RING_W` | This is *the* activity window.  Making the ring wider widens it automatically.  Records' `rcol` is a `uint8_t`, fine up to ~250 | 1 |
| 2 | Respawn of a dead record (timer sticks at FF, then 94FF is tried every frame) | `enemy_spawn` `enemy.c:361-405` (94FF) | home col must be in ring; `r == 0 || r == 0x23` refused (`:368`); not on screen: `dy < 0x18 && r >= 3 && r < 0x20` refused (`:370`), i.e. only ring cols 1, 2 and 0x20..0x22 (and any row 24+ below the window top) may spawn; and a 3x3 (tall: 3x5) free of sprite markers | `0x23` becomes `RW-1`; `3` stays 3; `0x20` becomes `VC+4` (first column right of the view plus the 4 margin).  The spawn band stays 2-3 columns outside the view, so pop-in remains off screen.  **Quirk to keep**: the rcol is stored before the free test (`:380`) | 2 |
| 3 | Enemy movement edges: step right refused at `rcol >= 0x22`, left at `< 2`, vertical at `0`/`0x23` | `ai_step` `ai.c:119-124` (vec 2); tall steps `ai.c:206,214` (`rcol < 1 || > 0x22`, `>= 0x22`, `< 2`) | `RW-2`, `RW-1`, 2, 1 | Per-overlay copies of the same edge rules in the ported overlays: EAI4 `A5AF`/`A606`/`A705` (`ai_eai4.c:115,122,240`: `>= 0x21`, `< 3`), EAI5 `A667`/`A6E3` (`ai_eai5.c:69,77`: `>= 0x20`, `< 4`).  Those are shot-spawn guards ("the muzzle cell must be 3 off the edge"), also `RW`-relative | 2 |
| 4 | Hero-relative position: ring col 0x11 is the hero body.  Chase direction, standoff distance, wake range | `ai.c:186-190` (shared `ai_hero_dirx`), `ai_eai1.c:38,66-73,124`, `ai_eai2.c:74-82`, `ai_eai3.c:24,102`, `ai_eai4.c:87,171`, `ai_eai5.c:48,120,188-197`, `ai_eai6.c` (via `ai_hero_dir`), `ai_eai7.c:53-61,114` | `rcol - 0x11`, `0x11 - rcol`, `<= 0x10` | `0x11` becomes `HB = HC + 5` (17 when off).  A purely mechanical `sed` into one inline `ai_hero_rcol(g)`.  Leave the `uint8_t` wraparound idioms (`(uint8_t)(rcol-0x11) < 10`) alone, only change the constant | 2 |
| 5 | Horizontal aggro ranges (all hero-relative, so unchanged by a wider ring): EAI1 bat wakes at rcol `0x0B..0x1A` (6 left, 9 right of the body, `ai_eai1.c:38`, A2A5); EAI3 `dx < 10` (`ai_eai3.c:173`, A6B7); EAI8 `dx < 15` (`ai_eai8.c:38`, A2FC+); shooters EAI4 A6BB and EAI6 A96F fire only with `rcol 8..0x12` (`ai_eai4.c:185`, `ai_eai6.c:186`).  Everything else is row-gated only: `ai_hero_dir(g, e, range)` compares *rows* (`ai.c:182-192`) | as listed | | **Recommend leaving them.**  An enemy 20 columns away in the extra space then patrols, falls, turns at walls and animates (it is live) but only attacks inside its original reach.  Scaling aggro by the extra width is an optional later knob (step 8), it changes difficulty | 0 |
| 6 | Hero/enemy contact and the sword probe | `hero_enemy_contact` `enemy.c:125-230` (751F), `combat.c:252-334` (6E99/74xx) | all relative to the hero cell via `game_hero_cell`, or ring deltas from a marker | Follows `hero_scr_col` automatically (`enemy.c:133,218` use `hero_scr_col + 4`/`+3`) | 0 |
| 7 | Marker placement: each active sprite writes `0x80\|i` into its ring cell and saves the cell under it (`under_sprite[]`) | `enemy.c:455-469`, `physics.c:104-111` (`remark_column`: after a scroll the new column's records get markers back) | ring col | Follows the ring | 1 |

### 2.2 Which cells are drawn and animated (render, `render.c`, `enemy.c`)

| # | What | Where | Widening | Risk |
|---|---|---|---|---|
| 8 | Background tiles: `sc` from 0..27 (or `-wx` extension for smooth scrolling, +/-1 col from the 4 margin) from `bg_ring` | `render.c:625-644` | `SCREEN_COLS` -> `VC` | 1 |
| 9 | Enemies: sorted into scan order, clipped at `sc -1..28`, the `ff[]` overlap array is `(19+3) x SCREEN_COLS` | `render.c:297-352,358` (3468, 34E3, 33E3 edge routines at sc 0..26 / 27 / -1) | The right-edge routine "34E3 = col 27" becomes `VC-1`, array stride `VC`.  Pure parameterisation | 2 |
| 10 | Shots (ring col 4..0x1F only), sparks (`c >= 27` clip at `boss.c:257`), spell sprites (cx -1..28) | `render.c:366-410` (8366), `render.c:413` (379B), `render.c:386-408` (896E) | `VC` | 1 |
| 11 | Cell animation (caverns 5..8): only ring cols 4..0x1F, rows 0..0x11, row-major; cavern 6 consumes `krn_random` in that order | `cell_anim` `enemy.c:549-568` (302C/315C) | Must cover the *visible* extra columns (otherwise water/lava stops animating at the old edge).  In wide mode the RNG stream differs from off anyway, so no fidelity cost, but **off must keep the exact loop** | 2 |
| 12 | Smooth scrolling `pos_of`: `ok` iff `sc -4..SCREEN_COLS+3` | `smooth.c:43` | `VC+3` | 1 |

### 2.3 Hero, fixtures, doors (physics, `physics.c`)

| # | What | Where | Widening | Risk |
|---|---|---|---|---|
| 13 | Hero pin 12 at `physics.c:939,1206,1221,1369` | 6FF9, 7D28 | `HC = 12 + E` (E extra columns each side).  `scroll_col` at entry = hero map col - HC - 4: find where it is computed and make it `HC`-aware | 2 |
| 14 | Scroll refill: `scroll_right` fetches `scroll_col + 0x23`, writes ring col `0x23`; `remark_column` | `physics.c:134-137` (68A0/68FF) | `RW-1` | 2 |
| 15 | Fixtures (elevators A/B, platforms C): `fixture_rcol` returns -1 when `d > 0x21` (82F8); the C erase handles ring edge cases `d > 0x25`, leftmost `>= 0x22`; `hero_on_fixture` `0x21 - rc` (82EC); `fixture_cell`-writes use `rc + k < RING_W` | `physics.c:655-660,741-756,697-698,673,835` | Every literal is `RW-3`, `RW-1`, `RW-2`.  Careful: the comment at `:683-686` documents that DL = 0x10 and the three matched columns 0x11,0x10,0x0F are hero-relative; they become `HB`-relative | 3 |
| 16 | Door arches: `door_view_col` returns -1 for `d > 0x27`, `c > 0x27` (the arch is 5 cells wide, drawn from col `vc-4`; `ncols = 40 - vc`) | `physics.c:610-634` (78DD) | `0x27` -> `RW+3`, `40` -> `RW+4` | 3 |
| 17 | Collision reads: `try_move_left/right`, `floor_under_hero`, ladders: all via `game_hero_cell` +/- ring deltas | `physics.c:166-215,911-1054` | Stride only (`RING_W`) | 1 |
| 18 | Hero-relative map columns `scroll_col + hero_scr_col + 4/5/3` used by nav (autopilot), fixtures, items, bosses | `physics.c:19,786`, `nav.c:465,482,822,874`, `boss.c:350`, `boss_*.c` (8-bit sums) | Already derived from `hero_scr_col`, nothing to do except where a literal 12 is written: `boss_crab.c:103` (`+12u`), `boss_meda.c:40` (`+16`) - boss rooms only, which stay original | 1 |

### 2.4 Projectiles and spells (`shots.c`)

| # | What | Where | Widening | Risk |
|---|---|---|---|---|
| 19 | Enemy shots are in **ring** columns (`uint8_t col`; 0 = dead, 0xFF = list end), spawned at `rcol + (0/1)`, moved +/-1 per frame, `shots_shift` adjusts them by 1 per ring scroll, wall test reads `ring[row*36 + col]` | `shots.c:60-100,134-139` (8422/85A5/864E/8639) | `RW` stride; `col == 0` still kills.  **Quirk to keep**: a right-flying shot that passes ring col 35 reads into the next row's left cells because the index is `row*36 + col`; with `RW` it does the same | 2 |
| 20 | Range/lifetime: not a window test.  Each shot has `life` (6..20 for straight shots, `0xFF` + a script for arcs) and `age`; it dies at `age >= life` (`shots.c:126`, 8455) | per-AI `s.life` | Nothing: a shot flies at most 20 cells whatever the view.  Shots from enemies in the extra space reach the hero only if they were inside 20 cells, which is the existing behaviour | 0 |
| 21 | Hero hit by a shot: ring cols `hero_scr_col + 4 (+1 facing left)` and +1 | `shots.c:95` (84B4/84C2) | Follows `hero_scr_col` | 0 |
| 22 | Spells: `magic_hit` needs the sprite in ring cols `2..0x21` (8C11 `rcol - 2 >= 0x20`); case 3 falls only when `rcol < 0x21`; spell 7 (`8918`..`8954`) hits **every** ring cell in rows -1..17 | `shots.c:172,311,248-253` | `RW-2`, `RW-3`.  Spell 7 loops `c < RING_W`: in wide mode the screen-wide spell then hits the wider ring, which is the natural reading.  Spells move 2 map cols/frame and live 10-12 frames (<= 24 cells), range stays | 2 |

### 2.5 Bosses and the off-ring rule

* `boss_ring_col` (`boss.c:132-140`, 96A3..96BB): returns CF when the column is beyond `0x23`.  Used to
  *place the boss's own shots*: ZELA bolts (`boss_zela.c:73`), MEDA drips (`boss_meda.c:103-106`),
  TORI eggs (`boss_tori.c:174`).  `boss_shot_template` (`boss.c:142-150`) itself is only a
  record decoder (cell, age, life, flags, damage from the overlay image); it has no window test.
  The off-ring rule is: a shot whose column is outside the ring is not created.
* `boss_part` (`boss.c:169-195`): a part outside the ring is not placed.  `boss_readback`
  (`boss.c:111-130`): same test.
* `boss_hero_col` clamps at the map width; several bosses read `scroll_col + 12/16/24`.

Boss rooms are tuned in absolute ring columns (CRAB limit col 0x10, DRGN 0x10..0x1E, MAO2 0x10..0x35,
TORI 0x0D/0x11, camera col 5..12).  See section 3: they stay original, so none of these change.

### 2.6 The `E900` cell machinery

The `E900` screen copy is 28x19 bytes: 0xFD "force redraw", 0xFF hero cell, 0xFC/0xFE message box and
animated cells.  The port holds no shadow, only: (a) the sprite hide rule above (a `ff[]` array,
2.2 row 9), (b) the message box 32-frame 0xFC marking (`physics.c:1320`, `render.c:454`), and
(c) `bg_ring`, the ring before the 315C animation step (`physics.c:981`, `render.c:625`).
A wide render needs (a) re-dimensioned and the message box (which is a fixed 208x16 at x 56, screen
pixel space) either left at its original x and centred on the playfield or left alone.  Risk 2,
and visual only.

### 2.7 Sound proximity (FF08)

`FF08` is **not** a window test.  `774E` (disasm `fight.asm:2215-2262`) squares |dcol|, |drow| between the
hero and the cavern's goal cell (`C013`/`C015`, the cell in front of the locked boss door) through
the tables `77C7`/`77D7` into a 0..N cue that rises as he approaches; it is zero unless both
distances are < 16.  The only ring test is `call 96A1` on the goal column, and 16 columns each side
of the hero always fit inside the 36-wide ring (16 left and 17 right of his column).  The port does
not implement the cue (`MUSIC.md:289,366`, `SNDADLIB 15A3` "not ported").  If it is ported later it
must use `HC`, not 12.  Risk 0 either way.

### 2.8 Other `RING_*` consumers (not window tests, but they must follow the stride)

`savestate.c:168-169` (the two rings are serialised raw), `trace.c:141,244` (`E000` is compared with the
oracle: **must stay 2304 bytes of stride 36 with the mode off**), `nav.c:771`, `ai_eai2.c:118-123`,
`ai_eai3.c:117-130`, `ai_eai4.c:98-123`, `ai_eai5.c:65-80`, `ai_eai1.c:244`, `ai_eai7.c:154`, `combat.c`, `boss.c`,
`test_physics.c`/`test_combat.c`/`test_boss.c` (check each for a literal 36).

### 2.9 The map seam

Maps wrap horizontally (`ring_fill` wraps at `map->width`).  A ring wider than a map duplicates columns, and
`remark_column` (equal `col`) would double-mark.  Cavern map widths must be checked against the largest
ring (`MAP_MAX_WIDTH` is only an upper bound, `map.c:46`).  If any cavern is narrower than the wide ring,
fall back to the original width for that map.

**Measured (step 0, `port/map_widths.c`, `make map_widths && ./map_widths ../zeliard`).**  All 31 system
maps are at least 42 columns wide, so none is narrower than the 36-column ring and nothing is duplicated
in the tier-0 view (view = ring).  Narrowest first: MP90 42 (boss-flag clear, the E6-only final room),
MP2D 52 (boss), MP84 64, MP62/MP7D/MP8D/MPA0 and the other boss rooms 70..73, MP21 96.  Cavern widths:
MP10 240, MP20 224, MP21 96, MP30/MP31 204, MP40 320, MP41 192, MP50/MP51 240, MP60 320, MP61 256, MP62 73,
MP70 208, MP71 196, MP72 128, MP80/MP81 256, MP82 192, MP83 128, MP84 64, MP90 42.  So the wide view needs
no clamp or pillarbox for map width.  (A wider ring, steps 3+, has the room up to 42 columns, i.e. E <= 3
on MP90; MP90 would then keep the original view.)  Boss rooms (`lvl_flags` bit 7) are pillarboxed regardless.

## 3. Bosses

**Recommendation: leave boss rooms exactly as they are.**  Render them with the original 28-column
view, centred in the wide frame with the stone frame stretched on either side (pillarbox), and run the
original 36-wide ring for the whole room.

Reasons:

1. The arenas are authored in absolute columns (2.5) and the boss AIs tie their behaviour to them: CRAB
   steps stop at col 0x10, MAO2 patrols 0x10..0x34, DRGN retreats right to 0x1E.  Beyond the walls the
   ring holds whatever the map has (wall fill or wrapped data); showing it adds nothing and could show
   the seam.
2. The boss AI has its own camera (`boss.cam_col`), and its off-ring rules (`boss_ring_col`, `boss_part`) place
   shots and parts using the 36-wide ring.  Leaving the room original keeps all of that byte-exact.
3. The boss fights are the most oracle-tested part of the port (HARNESS.md, 20+ scenarios).  Keeping them
   untouched in wide mode means the same scenarios still validate them with the flag on.
4. Boss rooms are small; the pillarbox is a one-frame transition, same as when a boss door is entered
   today (the room swap already reloads the map and resets the camera).

Mechanism: `ring_w`/`view_cols`/`hero_col` are per-map values set at map load (`game_ring_refill`,
shell cavern entry).  Boss/boss-room entry sets them to (36, 28, 12-or-cam_col).  Everything else
reads the parameters, so there is no special case in the boss code.  An option for later: an
"arena view" of 36 columns (the existing ring, no sim change) for boss rooms.

## 4. Presentation

### 4.1 How many columns

The 320x200 picture is shown at 4:3 (`video_display_size`, VGA's 1.2 pixel aspect), so it is 320 x 240
square pixels.  A target aspect `A` needs `W = 240 * A` pixels of width at the same scale:

| Target | Frame width W | Columns (8 px) | With 48 px stone sides, playfield |
|---|---|---|---|
| 4:3 (today) | 320 | 40 | 28 (224 px) |
| 16:10 | 384 | 48 | **36 (288 px)**: exactly the ring that exists today |
| 16:9 | 427 | 53.4, use 424 or 432 | 41 or 42 (328 or 336 px) |
| 21:9 | 560 | 70 | 58 |

Heights do not change: 19 rows (18 visible).  Round the playfield up to an even column count so the hero
and margins stay symmetric.

### 4.2 The frame and the HUD

The 320x200 composite today (`gfx.h:95-108`): top strip at (48,0) 224x13; stone side columns 48x200 at
x 0 and x 272; grey HUD panel at (48,158) 224x42 with three item-slot frames; the playfield (48,14) 224x144;
two cyan marks at (8,47) and (304,47).  The cavern HUD gauges and digits are at fixed absolute x
(`render.c:732-860`: LIFE bar at 84, GOLD at 76, ALMAS at 152, place name at 52+...).

Recommendation: **keep the 48 px stone sides at the very edges, widen the playfield, and leave the HUD
panel at its original size centred below the playfield**:

* Left and right stone: copy the original 48x200 art unchanged to x 0 and x `W-48`.
* Top strip: tile the 224 px strip horizontally (it is decoration; if the art has a visible seam,
  mirror alternate repeats).
* HUD: draw the existing 224x42 panel and all gauges at their original relative positions, offset
  by `(playfield width - 224) / 2`.  Left and right of it, fill with the panel's own grey (replicate
  its edge columns).  Because the HUD code takes no arguments for position today (absolute pixel
  constants, `render.c:739-860`) the cleanest way is a single `hud_x0` offset added to each blit.
* Stretching the frame art is the alternative; rejected, because it blurs the stone and the three item
  slots.

Implementation shape: a **wide framebuffer** (`WF = 320 + 16*E` pixels wide x 200) used only for the
cavern.  `render_frame(fb, g, h)` becomes `render_frame_w(fb, fbw, g, h)` with the `FB_W`/`PF_X`/`PF_W`
macros turned into parameters; `FB_W` stays 320 for every other screen.  Presentation already takes
`(sw, sh)` per call (`main.c:737`), so the town, shops, status and cutscenes simply stay 4:3
(letterboxed) inside the wide window.

Scope note: town (`town.c`, same 28-wide scroll window, `hero_scr_col 0..0x1B`) could get the same
treatment later.  The issue is about the cavern; don't start there.

### 4.3 Zoom (Z) and smooth scrolling (T)

* **Zoom** crops to the playfield + HUD, dropping the stone: `PRESENT_ZOOM_X 48, _Y 14, _W 224, _H 182`
  of a 320x200 reference (`present.h:101-106`, `present_zoom_rect` `present.c:90-103`).  Generalise to
  `x = 48, y = 14, w = sw - 96, h = 182` (derive from the source width; with 320 it is bit-identical).  The
  display shape used for the crop is `dw*cw/sw`, so it works for a wide source unchanged *provided* `dw` is
  set to the aspect-corrected size of the wide frame.  `video_display_size` returns the 4:3 size for the
  320x200 driver; for the wide frame, `dw = sw`, `dh = round(200 * 1.2)`.  Other `--video` drivers
  (CGA/EGA/HGC/Tandy, pair buffers) have their own display sizes (`video.h:39`); restrict wide mode to
  MCGA/VGA at first and refuse (log + disable) otherwise.
* **Smooth** is in framebuffer pixels, applied inside `render_frame` (`render.h:23-36`, `render.c:625`,
  `smooth.c`), and `smooth.h` states that it needs no presentation change.  So the two compose with no
  new code: smooth operates on whatever width the render has; zoom is a crop after.  What needs touching:
  the hardcoded `SCREEN_COLS` in `smooth.c:43` and `render.c:629` (both become `VC`), and the sprite
  clips `sc < -1 || sc > SCREEN_COLS`.  Smooth reveals one cell beyond the edge, which the 4-col ring
  margin supplies in the full wide mode; in the tier-0 "view = whole ring" mode (16:10, 36 columns) there
  is **no** margin, so smooth scrolling reads ring col -1 (the previous row's last column) at the edge:
  clamp, or draw the edge column only (cosmetic).  With zoom on, the crop cuts the
  frame, so any smooth slide at the playfield edge is clipped by the playfield clip (`render.c:16,34,49`)
  exactly as now.  The smooth modes of #138 (camera / full / soft) only change the offsets `smooth.c` hands
  `render_frame` (full: a per-object glide that can outlast the step, as a `start` and `end` pair; soft: an
  eased progress), so they compose with every zoom level and the wide view the same way.
* Pixel snapping: with Z on and a window that is not a multiple of the source, the existing integer
  prescale path (`present_prescale`) keeps working; it takes `(cw, ch)`.

### 4.4 Other things in the same layer

Touch layout (`touch.c`, `touch_set_content`), the M-key map viewer overlay, the OSD and `present_dump` all take
content rects from `present_view`, so they follow.  The web build (`__EMSCRIPTEN__`) creates one texture at
320x200; it needs a re-create on size change (only when entering/leaving a wide cavern).

## 5. Determinism: keeping "off" byte-identical

Principle: **no constant that mentions 28, 36, 12, 0x11, 0x23 ... survives except as the value of a
function of three per-map parameters**, set once at map load:

```c
typedef struct WideCfg { uint8_t extra;      /* E: columns added each side, 0 when off */
                         uint8_t vc;          /* view columns = 28 + 2E */
                         uint8_t rw;          /* ring stride = vc + 8   = 36 + 2E */
                         uint8_t hc; }        /* hero screen col = 12 + E */
```

* `g->wide` is zeroed by default.  `wide_cfg(g)` returns `{0,28,36,12}` when `g->wide_on == 0` or
  the map is a boss room, a too-narrow map, or the `--video` driver is unsupported.
* All window tests go through inline helpers: `ring_w(g)`, `view_cols(g)`, `hero_col(g)`,
  `hero_rcol(g)` (= `hc + 5`), `ring_last(g)` (= `rw-1`), `edge_lo/edge_hi`.  `RING_W` and the other
  macros are deleted by the refactor so the compiler finds every use.
* The ring storage is `RING_STRIDE_MAX * 64` bytes; the live part is `rw * 64`.  `RING_SIZE` becomes a
  function (`ring_size(g)`) except in `trace.c` and `savestate.c`, which keep the 36 layout (below).
* **The refactor is its own commit and must be a no-op**: step 1 below lands the helpers with `rw = 36`
  hard-wired.  Verified by byte-exact `--trace` equality over the whole scenario library
  (`tools/harness/trace_eq.py` against a trace taken from `main`), `make test` counts unchanged, and
  `make verify`.
* **Tests that guard "off"**:
  1. `trace_eq.py` main vs branch, every `tests/scenarios/*`, with the mode compiled in but off.
  2. "Forced-wide with E=0": a debug flag takes the wide code paths (variable framebuffer width, wide
     render function) with `extra = 0`; its trace and its PNGs must equal off's.  This catches
     off-by-one bugs in the plumbing without needing a wide oracle.
  3. Compile-time assertion that `wide_cfg(&g_default)` equals the old constants.
  4. `make monkey`/`soak` (`--san --check`, droplet only) with the mode off and on.
* **Trace and oracle**: `--trace` forces the mode off (error if `--wide` is combined with it), so
  `E000` always means 2304 bytes of stride 36.  Likewise a harness run never loads a wide save.
* **Savestate** (`savestate.c`): the two rings are written raw.  Save the mode's `(extra)` in the
  header and refill the ring on load if it differs (`ring_fill` is deterministic from the map and scroll),
  or version the file.  `bg_ring` is refreshed every frame, so it need not be saved wide.
  `.usr` saves (the original format) hold no ring and are unaffected.
* **RNG**: wide changes the stream (more enemies act, more `krn_random` calls), so a wide run never
  matches an off run past the first extra enemy action.  That is expected: wide is not compared with the
  oracle at all, only with itself.

## 6. Plan

Sizes: S <= half a day, M ~ 1 day, L = 2-3 days, XL = a week+ (agent-sized units; rough).  Every step merges on its own and
leaves the mode off; the oracle scenarios and `make test` must stay clean at each one.

| # | Step | Size | Verification (mode off) | Verification (mode on) |
|---|---|---|---|---|
| 0 | **Measure**: min cavern map width; list `RING_W`/`36`/`0x23`/`0x11` literals; add `tools/` script that greps them | S | - | records the baseline and the max safe `E` |
| 1 | **Presentation plumbing with E=0**: `FB_W` -> a runtime `fb_w` for the cavern render, `PF_X/PF_W/render_screen_frame/render_hud` take a width and an x offset, `present_zoom_rect` derives from `sw`.  No flag, no sim change.  Includes the wide frame composition (tiled top strip, HUD offset), in code that only runs when `fb_w != 320` | M | `trace_eq` and PNG equality on all scenarios; `make verify`; `test_present`, `test_smooth` | forced-wide with `fb_w=320` equals off |
| 2 | **Tier 0: 16:10 shows the whole ring** (view 36 = `vc` > 28, ring untouched): new `--wide 16:10`, cavern only, `view_cols = 36`.  The sim keeps `hero_scr_col = 12`; the view starts at ring col 0 (4 columns earlier), so the hero is drawn 16 columns in, at `PF_X + 16*8`.  Render functions take `vc`; spawn band, ring edges untouched | M | as step 1 | screenshots in 4 caverns; check enemies at ring edges move and sprites clip at the true edge; smooth with T on; zoom with Z on; boss door entry re-pillarboxes |
| 3 | **Refactor: the runtime width, no-op.**  `RING_W` -> `ring_w(g)`, `game_ring_add(g, ...)`, the hero-rcol helper `0x11` -> `hero_rcol(g)`, the edge helpers.  All values still constants (36, 17, ...) | L (large diff, mechanical, ~120 sites + tests) | byte-exact `trace_eq` over all scenarios and `make test` counts unchanged.  Do this one with the compiler as the guide: delete the macros first | none |
| 4 | **Make the values settable**: `g->wide` (extra), `ring_fill`/`scroll_*` use `rw`, `hero_scr_col = hc` at the four entry points, `scroll_col` placement at map entry, savestate header. Mode still not exposed on the command line | M | as step 3 | forced-wide with `extra = 0` equals off (trace + PNG); a new `test_physics` case with `extra = 4`: walk the first cavern end to end, assert the ring equals `ring_fill` from the map at each step |
| 5 | **Enable wide sim**: `--wide <aspect or +N>` and config key; cavern only; renders at `vc`; spawn band, `ai_step` edges, EAI4/5 muzzle guards, door arches, fixtures `0x21..` rewritten in terms of `rw` | L | as step 3 | per-AI test in `test_combat`: for each of the 8 overlays, an enemy placed in the extra columns acts (moves, turns, shoots) and a `E = 0` control is identical; fixtures and doors: a map with a lift near the left/right edge (find with the map viewer) |
| 6 | **Cell animation + render details** (anim over `vc`, `ff[]` stride, message box centring, smooth `ok` range) | S | as step 3 | caverns 5..8 water/lava animate to both edges; smooth scroll visual check |
| 7 | **Boss rooms and map-load rule**: boss entry and too-narrow maps force (36,28,12); test the transition both ways incl. a save made inside a boss room | M | all boss scenarios clean | boss scenarios with the flag on (they run original geometry, so should still pass the oracle comparisons by construction - run them as a regression, expect zero diff) |
| 8 | **Optional: aggro scaling** (bat wake, EAI3 `dx<10`, EAI8 `dx<15`, shooter windows scaled by `vc/28`) behind its own sub-flag | S | n/a | feel test only; keep disabled by default |
| 9 | **Docs, config, touch layout, web texture resize, `--wide` in the settings dialog** | S | `test_config` | - |

Total: ~8-10 days of focused work.  Steps 1-2 ship a visible, risk-free feature (16:10, zero sim change) on
their own, even if 3-5 never happen.

## 7. Risks and rabbit holes

1. **Step 3 (the stride refactor)** is the big one: ~120 `RING_W` sites in `physics.c`, `ai*.c`, `enemy.c`, `boss*.c`,
   `shots.c`, `combat.c`, `nav.c`, the tests, `savestate.c`, `trace.c`.  `game_ring_add` has no `g` parameter today.
   The fidelity-critical part is that the **original's pointer quirks survive** (column -1 lands in the previous
   row, shots running past col 35 read the next row, `0x23` is the last column, the edge refusals): keep them
   expressed on the runtime stride, never "fixed".  Do it with a global compile-fail sweep and a differential trace; do
   not hand-edit and eyeball.
2. **The hero constant 0x11** appears with several encodings: `0x11`, `0x10`, `0x0F`, `0x12`, `0x13`, `8`, `0x0B`,
   `0x1A`, and `uint8_t` wraparound comparisons.  Each is hero-relative: a missed one makes enemies
   in a wide ring chase/flee toward col 17 instead of the hero.  Grep alone will miss encodings such as
   `(rcol - 0x11)` inside macros.  Mitigation: the step-5 per-AI test with `E > 0`.
3. **Fixtures and door arches** (2.3 rows 15-16) hold 0x21..0x27 literals that are edge-of-ring tricks tied to the
   original's off-by-ones.  Highest chance of a subtle bug, which would show as a missing platform or
   ghost arch only at the extra edges.  Test with a hand-built map near a lift.
4. **Cavern map width < ring width**: duplicated columns and double-marked records.  Measure in step 0; fallback
   to the original ring for that map.
5. **Frame art**: the stone top strip and HUD panel were never designed to tile.  Visual polish only, but
   plan a mirror-tile and a review of the screenshots; not a blocker.
6. **Other video drivers**: CGA/EGA/HGC/Tandy compose on pair buffers with their own display sizes.  Restrict wide mode to MCGA at first.
7. **Aggro/difficulty**: with unchanged aggro ranges the wide ring is mostly more visible, not more dangerous;
   but enemies off screen on the left/right now shoot into the view from 20 cells (shot life), and an
   enemy offscreen in the original can now be seen walking in.  Players will feel it.  It is
   opt-in.
8. **Respawn pop-in**: the spawn band stays outside the view only if it is `VC+4` and not left at `0x20`.
9. **Performance**: the `memmove` of the ring per scroll step is `64*rw` bytes (up to ~3.4 KB), irrelevant.
10. **Anything else that persists the ring layout**: replay/trace tooling, `tools/harness/port2base.py`,
    `test_*` fixtures with hard-coded ring offsets.  Step 3 will find them.
11. **Town and other screens**: out of scope; they remain 4:3 inside the wide window.

## 8. What steps 0-2 built (issue #126)

Presentation only, no simulation change.  Off (the default) every byte is as before; wide is never drawn
under `--trace`, `--headless`, `--screenshot` or a harness run (`--wide --trace` is an error).

**Step 0, measure.**  `port/map_widths.c` (`make map_widths`): the table is in section 2.9.  No cavern is narrower
than the 36-column ring (the narrowest is MP90 at 42), so no map needs a clamp or a pillarbox for its width.

**Step 1, plumbing.**
* `render.c` takes its geometry from four statics set for the length of one `render_frame_view(fb, g, h, &view)`
  call: the framebuffer stride, the playfield's left edge, and `lo` / `hi` extra ring columns each side (0..4).
  Defaults give every stock expression back, `render_frame` is the same code, and the 320-wide paths (HUD,
  dissolve, fade-in, burst) keep their constants.  A `{0,0}` view is checked byte-equal to `render_frame`.
* `render_wide_frame` lays the stone frame out for the wider framebuffer (section 4.2): the 48 px sides at the
  edges, the 224 px strip above tiled in phase with the centred copy, the 224 px HUD panel centred with its
  edge columns repeated out to the stone.  The HUD, item slots and Tear icons are still drawn by their own
  absolute-pixel code in a 320x200 scratch screen; `render_wide_hud` copies that centre band (rows 0..12 and
  158..199) across.  So no HUD code changed.
* The message box (a fixed 208x16 at x 56) is composed in a 320-wide scratch and copied, centred.
* `present_zoom_rect`: a source between 320 and 640 wide is the wide frame, crop x 48, w = sw - 96.  The display
  shape of a wide source is `sw` x 240 (same pixel shape as MCGA, more of them).  Every filter, crt-curved included,
  samples any source size, so nothing else changed there.  The OSD, the touch layout and the M map viewer work in
  window space.
* `main.c`: the one streaming texture follows the picture (`tex_upload` re-creates it on a size change); the
  window opens in the 16:10 shape when wide is set, and W resizes a plain (not maximised or fullscreen) window by
  384/320 so the extra width is not letterboxed away (on the web the canvas follows through the page's `fit()`).
* `video_mcga_n_to_rgb`: the MCGA stage for any pixel count.  Wide is MCGA only; the other drivers stay as they are.

**Step 2, the ring in the margins.**  The margin columns are filled from the map by `ring_fill` and carry sprite
markers like any column, so the renderer needed no new data, only its clips widened (all to `lo`/`hi`):
* background cells (ring col `sc + 4`, `sc` from `-lo`); a smooth slide reveals one cell beyond the ring, which
  is read from the map itself (columns `scroll_col - 1` / `scroll_col + 36`) because a ring index there would be
  the neighbouring row's;
* enemies: the E900 overlap array (`ff[]`) is `cols` wide and its three edge routines (3468 interior, 34E3 right edge,
  33E3 left edge) are those of the wider view, so a sprite at ring col 35 is drawn like one at screen col 27 today;
* shots, spell sprites, the hero (`VX(hero_scr_col)`: ring col 17, 16 cells in) and the sword block likewise.
* `render_wide_ok(g)`: a boss room (`boss_map`), the walk-in, the encounter card (and its fade), the death
  dissolve and its pictures, the status screen, the Tear scene and boss death sparks are not wide; they are
  presented as 320x200, centred in the window by the content rectangle (so pillarboxed in a 16:10 window).  The
  same holds for the F7 / F9 dialogs and a spell-7 burst while they are up.
* Known gaps, all deliberate: (1) the animated cells of caverns 5..8 are advanced by `cell_anim`, which is simulation
  state and consumes `krn_random` in cavern 6, over ring cols 4..0x1F only, so the margin water and lava is
  static (step 6 of the plan, with the wide sim); (2) respawns happen at ring cols 1, 2 and 0x20..0x22, which are now
  inside the picture, so an enemy can pop in a couple of cells from the edge (the spawn band moves out with step 5);
  (3) nothing newly visible has a wider aggro range, as recommended in 2.1 row 5.

Controls: `--wide`, `wide=` in zeliard.ini, the `W` key (action `wide`, rebindable via `key.wide`) with an OSD flash,
and a checkbox in the web start screen's Display settings.  Tests: `test_smooth` (the layout and the render: 29 checks),
`test_present` (the zoom crop and the wide frame through every filter), `test_config`.

### 8.1 Zoom-out levels (Z in the wide view)

Two more levels past the 36 x 18 picture, still presentation only.  In the wide view Z cycles
**cropped -> normal -> zoom-out 1 -> zoom-out 2 -> cropped** (`ZOOM_*` in `render.h`; outside the wide view Z
is the plain crop on / off it always was).  The level is the number in `zoom=` (0 normal / off, 1 cropped, 2 and
3 the zoom-out levels; `on` / `off` still parse), the OSD names it (`ZOOM: CROPPED`, `NORMAL`, `OUT 1`, `OUT 2`),
and the web start screen's Zoom select shows it (zeliard.ini stays the source of truth).  A level 2 or 3 left in
the file with W off is shown as "off".

| Level | `zoom=` | Cells (cols x rows) | Frame | Display shape (a row is 1.2 columns) | Live | Scenery only |
|---|---|---|---|---|---|---|
| normal | 0 | 36 x 18 | 384 x 200 | 1.60 (16:10) | all | none |
| cropped | 1 | 36 x 18 | the same, stone frame cropped | | all | none |
| zoom-out 1 | 2 | 36 x 24 | 384 x 248 | 1.29 | all 36 x 24 | none |
| zoom-out 2 | 3 | 62 x 28 | 592 x 280 | 1.76 (about 16:9) | the 36 ring columns x 28 rows (all 62 with the wide simulation, 8.4) | 13 columns each side (none with the wide simulation) |

Why these sizes.  The frame is `96 + 8 * cols` wide (48 px stone each side) and `56 + 8 * rows` high (14 px
strip above, the 42 px HUD panel below), shown at a pixel shape of 1.2:1.  At 36 columns, 16:10 is exactly 18
rows, so **zoom-out 1 cannot stay 16:10**: 24 rows (3 above the window's row 0, 3 below its row 17) is 6 more rows,
a third more game, and the frame comes out 1.29:1, close to 4:3 (it is pillarboxed in a 16:10 window, filling 81% of
its width; the stone sides are not stretched to fill).  Zoom-out 2 takes 28 rows (5 more each way) and the columns
that make that 16:9: 62, i.e. 13 each side past the ring.

**Rows are live.**  The ring holds all 64 rows and activity is by column (`ai_map_col_to_ring`, `enemies_update`),
so an enemy, shot, spell, lift or the sparks in a row above or below the 19-row window is already simulated and
already has its marker in the ring (`enemy.c:455-469`); nothing in the simulation had to change.  The only
thing that was window-bound was the renderer: the E900 overlap array (`ff[]`) and its pre-scan row / last row rules
are now counted from the view's top edge rather than the window's row 0 (the original has no such machinery
outside its window, so the same rules are extended), the clips of shots, spells, the hero and the blade are the
view's, and a row's offset from `scroll_row` is taken as a signed value mod 64, so the view wraps at the top and
bottom of the 64-row ring exactly as the ring does (cavern 1's start, `scroll_row` 61, is such a case).  The
hidden row 18 of the stock window is a visible row from zoom-out 1 on.  The message box keeps its place relative
to the window, near the hero, not the top of the view.

**Columns past 36 are scenery only.**  The simulation does not know them (the ring is 36 wide), so no enemy, shot,
spell or moving fixture is drawn there.  They are the map's tiles, read row for row from `map->grid` the way the
smooth slide's revealed column already was, and the lifts, gates and platforms whose cells fall there are drawn
static where their record has them (they are written into the ring only, and a record out of the ring is not
moved).  Doors, signs and the animated cells of caverns 5..8 are not drawn there (doors' arches and the 315C
animation are ring state); the same is true of the water and lava in the extra rows of the zoom-out views (the
animation pass covers the 18 window rows).  These columns are shaded by a quarter (x 3/4 in the RGB, `shade_scenery`
in `main.c`): the unshaded picture invited the reading that an empty stretch of rock beside the hero is where
enemies *could* be, and at 13 columns a side that is a third of the picture; the step in brightness shows where the live
world ends, and it is slight enough not to spoil the scenery.  **Steps 3-5 (a wider ring) make these columns live** (done, 8.4):
the live span then follows the ring width, and `render_live_span` (the shaded band's edge) is the one place that
changes.  A map narrower than the view (`lo + hi + 28 > width`, none of the cavern maps, only the 42-column MP90)
falls back to zoom-out 1.

**Frame.**  `render_wide_frame(sf, w, h)` lays the furniture out for a `w x h` framebuffer: the stone sides run the
full height (the extra rows repeat rows 60..139 of the stone, forwards then backwards, which hold none of its marks),
the strip above is tiled, and the HUD panel moves to the bottom 42 rows (`render_wide_hud` copies the HUD band
there).  `present_zoom_rect` for a source 320..640 wide is x 48, y 14, w = sw - 96, h = sh - 18, so the crop works at
any of the heights.  The window is resized to follow the picture's shape (height kept) on a level change when it is
a plain window; in the web build the canvas follows and the page's `fit()` reruns on its width / height attributes,
fullscreen included (the page owns fullscreen).  The smooth slide's `pos_of` accepts rows up to `SMOOTH_ROW_REACH`
(16) from the window, so sprites in the extra rows slide like the rest.

Tests: `test_smooth` `zoom-out levels` (the layout of each level, the ring's rows in the extra rows and their
wrap at 64, an enemy, shots and a lift in the extra rows, the scenery columns from the map, the live span, the
furniture and the HUD band at 592x280 and 384x248), `test_present` (the crop and the view of the taller sources),
`test_config` (`zoom=0..3`).

### 8.2 Step 3: the runtime ring width (a no-op)

`RING_W` / `RING_SIZE` are gone.  `physics.h` defines the geometry as functions of one value, E (columns added each
side): `RING_W_OF(e)` 36+2E, `VIEW_COLS_OF(e)` 28+2E, `HERO_COL_OF(e)` 12+E, `HERO_RCOL_OF(e)` 17+E, and the inline
helpers every site uses read E from `ring_extra(g)`, which returns 0: `ring_w(g)`, `ring_size(g)`, `ring_last(g)`
(0x23), `edge_hi(g, k)` (`ring_w - k`: 0x22, 0x21, 0x20), `view_cols(g)`, `hero_col(g)` (the pin 0x0C),
`hero_rcol(g)` (0x11) and `ring_delta(g, dr, dc)`.  `game_ring_add` takes `g`.  Step 4 only has to make
`ring_extra` return a per-map value (and raise `RING_STRIDE_MAX`, below).  A `_Static_assert` in `physics.h` pins
`E = 0` to the old constants (36, 2304, 28, 0x0C, 0x11, 0x23, 0x20); it is compile-time so the `make test` count is
unchanged.

What moved where:
* stride: every `RING_W` and every stride-encoded delta the macros did not cover (physics.c `+0x6D` row+3/col+1,
  `+0x49` row+2/col+1, `-0x23` row-1/col+1, `-0x25` row-1/col-1; the AI probe tables, now (row, col) pairs);
* the last column and the right edges: `scroll_right`'s 0x23 refill, `ai_step` / `ai_tall_step` 0x22 / 0x23,
  `enemy_spawn` 0x23, the EAI4 / EAI5 muzzle guards (0x21, 0x20), `magic_hit` 8C11 and the spell-3 fall (0x20,
  0x21), `fixture_rcol` / `hero_on_fixture` 0x21 (with `hc` = HC+4 the latter is HB-relative by itself, as 2.3
  row 15 asks), the C erase 0x25 / 0x22, the door arches 0x27 / 40 (`ring_w + 3` / `+ 4`), `boss_ring_col` 0x23;
* hero-relative: 0x11 and its encodings 0x10, 0x0F, 0x12..0x14, 8..0x12 in `ai_hero_dirx` and EAI1..7, written
  `hero_rcol(g) +/- k`; the aggro widths themselves (10, 7, `dx < 10`, `dx < 15`) are unchanged (2.1 row 5);
  the pin `0x0C` at its four places and `game_place`'s `col - 16` (`hero_col + 4`);
* view-relative: the spawn band 0x20 and `cell_anim`'s 4..0x1F (`view_cols + 4`), and `shots_draw_pass`'s
  0x1C (`view_cols`);
* presentation: `render_live_span` takes `g`, `smooth_fixture_rcol` takes the stride, and the zoom-out scenery
  columns start past `ring_last(g)`;
* `trace.c` and `savestate.c` keep the 36 layout (`RING_SIZE_ORIG`); boss-room literals (camera 0x29 / col 5,
  the bosses' own columns) are untouched (section 3).

Kept as they were, on purpose: column -1 of a row is still the previous row's last cell and a delta still wraps
only through `game_ring_add`'s single wrap.  `game_ring_index(g, row, col)` is still unwrapped, so a shot in ring row
63 at column 36 or more reads past the ring: in the original that is E000+0x900 = the E900 screen shadow, in the port
the struct fields after `ring[]`.  That is why the storage is still `RING_STRIDE_MAX` = 36 columns: a larger
array would change what that read sees.  Step 4 raises it and decides what the overflow reads.

Verified on a droplet against `main` (649c61e): the port's `--trace` of all 85 `tests/scenarios/*.zs`, byte-identical
(`cmp` and `trace_eq.py`), and their 50680 trace PNGs (every frame, or the scenario's `png-every`) identical; the wide view
(`render_frame_view` at all four zoom levels, plus `render_live_span`) of every traced cavern frame of 12 cavern
scenarios (caverns 1 and 4-7, lifts, gates, respawns: 10944 pictures) byte-identical to `main`'s; `make test` 2811 assertions in
14 binaries, all pass, counts agree with the docs; `make verify` 235 comparisons green.  No oracle run: the
traces are those of `main` byte for byte.

### 8.3 Step 4: the ring width settable (debug only)

`ring_extra(g)` now returns `Game.wide`, E, and the ring storage is the widest stride: `WIDE_E_MAX` = 13,
`RING_STRIDE_MAX` = `RING_W_OF(13)` = 62 columns (3968 bytes; `bg_ring` likewise).  13 is the zoom-out 2 view of
8.1: 62 columns, the 36 of the ring plus 13 each side, so at E = 13 that whole picture is ring, i.e. live.  The live
part of the storage is `ring_size(g)` = (36 + 2E) x 64; `ring_fill`, `scroll_left` / `scroll_right` (the `memmove`
and the refill of column `ring_last`), `remark_column`, the pin (`hero_scr_col = hero_col(g)` = 12 + E at
`game_init`, `game_place`, 6FF9 and the walk-in's 7D28) and `game_place`'s `scroll_col = col - (12 + E) - 4`
already went through the helpers in step 3, so they needed nothing more.

**Who sets E.**  `game_place` (every map entry: a door, a cave record, a death restart, a state load's re-entry)
sets `g->wide = game_wide_for_map(g, map)` before it places the camera, fills the ring and loads the fixtures and
records, so E is fixed for the stay on that map.  The rule: the requested `Game.wide_req` (capped at 13), or 0
when the map is a boss map or a boss room (`lvl_flags` bit 7 / bit 6: section 3; the post-boss refill keeps
the 0 it entered with) or narrower than `WIDE_MIN_MAP_W(E)` = 36 + 2E + 5.  The `+ 5` keeps the door arch's "off
the ring" test (7981: ring column > `ring_w + 3`) unambiguous, so a column just left of the ring never wraps
round to look like one past its right end; the original has that margin on its narrowest map (MP90, 42 = 36 + 6).
There is no clamp to a smaller E: a map that cannot take the requested E takes 0 (section 2.9).  `map_widths`
now prints each map's largest E.  At E = 13 every cavern map keeps 13 except **MP84** (64 columns; it would take
up to 11), which falls back to 0; the boss maps (MP1D, MP2D, MP3D, MP4D, MP5D, MP6D, MP73, MP7D, MP8D, MPA0) and
the boss room MP90 are 0 by rule.  At E = 4 only the boss maps and MP90 are 0.

**The debug switch.**  `ZEL_RING_EXTRA=E` (0..13) in the environment sets `wide_req` after `shell_init`; it is not
in `--help`, not a config key and not on any key.  `--trace` forces it to 0 (with a note on stderr), so `E000` in
a trace is always 2304 bytes of stride 36; `ZEL_RING_EXTRA=0 --trace` is the "forced, E = 0" run of section 5.  The
picture is still the 28-column window at ring columns 4..31 (below), so it is for tests and for looking, not for
playing.

**The ring tail (the row-63 read).**  `game_ring_index` is not wrapped (6D6E), so a shot in ring row 63 past the
last column (`shots.c` 846F's wall test) reads past the live ring: in the original E000 + 0x900.. is the E900
screen shadow, in the port it has always been the `Game` fields after the 2304-byte `ring[]` (the four render
fields `hero_drawn_*` / `sword_blk_*`, 24 bytes with padding, then `bg_ring[]`).  Choice: keep that, for every E,
rather than model E900.  The read goes through `ring_peek(g, p)`: below `ring_size(g)` it is `ring[p]`, past it
the struct bytes that follow the storage at the same offset past the live end, `((uint8_t *)g)[offsetof(ring) +
RING_CAP + (p - ring_size)]`.  With E = 0 those are exactly the bytes the old 2304-byte array overran into
(the fields after `ring[]` are unchanged and a `_Static_assert` pins the layout: `hero_drawn_ok` right after the
storage, `bg_ring` 24 bytes on), so the trace cannot move; it is also now a defined read of the object rather
than an out-of-bounds index.  Modelling E900 would be more faithful but would change E = 0 wherever such a shot
exists, which this step must not.  Every other ring index was checked to be wrapped (`game_ring_add`,
`wrap_down`) or a record's own column (< `ring_w`).

**Savestate.**  A state saved with E > 0 is version 2 (`SAVESTATE_VERSION_WIDE`): one byte E before the two rings,
which are then `RING_W_OF(E)` x 64 each.  E = 0 still writes version 1, byte for byte as before; both load.  A
loaded state keeps the E it was saved with whatever the loading run asks for, since every ring column in it
(`scroll_col`, `hero_scr_col`, the records' `rcol`, the shots) is in that geometry; the next map entry derives E
from the request again.  `--state-load` under `--trace` refuses a version-2 state.  (docs/HARNESS.md 9.1.)

**Tests.**  `test_physics`: `wide rule` (the per-map rule, its fallbacks, and the table over all 31 system maps
at E 4 and 13) and `wide walk 0 / 4 / max`: MP10 with a corridor carved through rows 4..9 over a floor at row 10
(no doors, records or fixtures), walked 252 columns east and back west at E 0, 4 and 13; after every step all
`ring_w` columns of both `ring` and `bg_ring` are `ring_fill`'s (map columns `scroll_col ..`), the hero is on the
corridor one map column further and on his pin 12 + E, and `ring_peek` past the live ring reads the tail.
`test_playthrough`: `state_wide_unit` saves MP10 at E 4 (version 2), loads it into runs asking for E 0 and E 4,
and checks the ring, camera and records and the 75 frames after it against the saved run; an E = 0 state is
version 1.  `make test` 2851 assertions (physics 178, playthrough 187).

**Verified** on a droplet against `main` (41fc69b): the port's `--trace` of all 85 scenarios with PNGs (every frame
or the scenario's `png-every`: 50680 pictures) and, on 14 cavern scenarios, the wide view (`render_frame_view` at
all four zoom levels plus `render_live_span`, 12268 dumps) byte-identical to `main`'s, for the default run and for
`ZEL_RING_EXTRA=0` (`cmp` and `trace_eq.py` over every trace); `make test` and `make verify` (235) green.  All 85
scenarios were also played at E = 4 and E = 13 (a test build that lets `--trace` take E, ASan + UBSan): no
sanitizer report after the one fix below (they diverge from the oracle from the first extra enemy, as expected).
One latent UB surfaced there and is fixed without changing any output: `render.c`'s E900 overlap array formed
`&ff[u * cols + sc]` for a sprite left of the view (`sc` -2..-4) on the view's top row before testing `sc`.

**What E > 0 still got wrong after step 4** (all fixed or decided in step 5, 8.4).  Nothing below was reachable without the debug switch.
1. The picture: the renderer still draws the 28-column window at ring columns 4..31 (`sc + 4`, `SCREEN_COLS`), and
   the wide view's `lo` / `hi` are still counted from that window, so the hero, pinned at screen column 12 + E, is
   drawn E columns right of centre (at E 13 at the right edge, column 25) and the right part of the live ring is
   never shown.  Rendering at `view_cols(g)` around the pin is step 5; `render_live_span`, the zoom-out
   scenery columns, `smooth.c`'s `pos_of` range and the sprite / shot clips go with it.
2. The walk-in (7C6E) still slides the hero in pixel space to the old position (x 40 / 256) and then he snaps to
   the new pin, E columns away.
3. What falls out of step 3's helpers already moves with the stride: the spawn band (ring columns 1, 2 and
   `view_cols + 4` .. `ring_w - 2`), `ai_step`'s edges, the EAI4 / EAI5 muzzle guards, `magic_hit`, the door arches,
   the fixture edges, `shots_draw_pass`'s kill column and `cell_anim`'s column range.  They are expressed for the
   full `view_cols` view that step 5 will draw, so with today's 28-column picture enemies can spawn and water stops
   animating in plain sight; step 5's per-AI tests (an enemy in the extra columns moves, turns and shoots) and
   step 6 must check them for real.
4. MP84 falls back to the original ring at E 13 (a level change of view on the way into it); clamping it to E 11
   instead is a choice for step 7's map-load rule, as is the transition into and out of boss rooms.
5. Aggro ranges are unchanged (2.1 row 5): enemies newly live in the extra columns patrol but attack only from
   their old reach.

### 8.4 Step 5: the wide view runs the wide simulation (and the render half of step 6)

**What the player gets.**  With `W` on (or `--wide`, `wide=1`; MCGA only, never under `--trace`, `--headless` or a
harness run) every cavern map is entered with `E` = `WIDE_E_MAX` = 17, clamped to what the map takes, and every zoom
level is a window onto that live ring, centred on the hero as before: normal and cropped 36 x 18, zoom-out 1 36 x 24,
zoom-out 2 62 x 28.  `Z` never touches the simulation (no refill, no RNG change); it only changes how much of the
ring is shown.  In zoom-out 2 nothing is scenery any more: enemies walk, turn and shoot across the whole picture,
lifts and platforms move, doors are drawn, water and lava animate, and shots fly to its edges.  The 3/4 dimming
(`shade_scenery`, main.c) is driven by `render_live_span`, so it now shades only columns that really are past the
ring: a map that takes a smaller E (and, until 8.5, a cavern entered before `W` was pressed).  With `W` off the game is the
original, byte for byte.

**Why 17 and not 13.**  Step 4 sized the ring so that the zoom-out 2 picture (62 columns) *is* the ring (E 13).
That makes the picture live, but it puts every ring-edge rule in plain sight: respawns happen at ring columns 1, 2
and `view_cols + 4` .. `ring_w - 2`, a column scrolled in arrives with its records at the ring's last column,
`ai_step` stops enemies at 2 / `ring_w - 2`, a platform is drawn only up to `ring_w - 3` and erased past it, door
arches are clipped at the ends.  The original hides all of that in the 4 columns each side its window does not show.
E 17 gives the same structure one level out: `VIEW_COLS_OF(17)` = 62 is exactly the zoom-out 2 picture, and the ring
(70 columns) keeps 4 hidden columns each side of it.  So the respawn band is off screen at every zoom level, nothing
pops in at the edge (it walks or scrolls in), and the spawn band is "just outside the live picture" as the original's
is.  `RING_STRIDE_MAX` is 70 (4480 bytes per ring); every helper of step 3 already takes the stride from E, so the
sim needed no new code for it.

**Per-map E: a clamp, not a fallback.**  `game_wide_for_map` now gives a map that is too narrow for the request the
largest E it takes, `WIDE_E_FOR_W(width)` = (width - 41) / 2 (the step-4 margin `WIDE_MIN_MAP_W(E)` = 36 + 2E + 5 is
kept).  At E 17 that is **MP84 11** (64 columns) and **MP62 16** (73); every other cavern map takes 17; the boss maps
and the boss room MP90 take 0 by rule (section 3).  `map_widths` prints the table.  A map with E < 17 shows the
columns past its ring as scenery in zoom-out 2, dimmed (MP84: 2 a side; MP62: none, its 68-column ring covers the
62 with 3 columns to spare on the left and 3 on the right, one of which is in its spawn band).

**The renderer, re-based on E** (`render.c`).  Screen cell 0 of the renderer is now ring column `RC0` = 4 + E (it was
4): the 28 columns its "window" means are the middle 28 of the ring's view, and the hero, pinned at sim column
12 + E, is drawn at the renderer's column 12, so every view (lo / hi) is laid out around him exactly as at E 0.
Every ring-to-screen expression goes through `RC0` (background tiles, the map read past the ring, enemies and their
E900 overlap rules, shots, spell sprites, the smooth fixture pass, the scenery fixtures) and every hero /
blade / swing-picture column subtracts E.  `render_live_span` is "the ring's columns", whatever E and the view.  The
320-wide frame (`render_frame`: the walk-in, the encounter card, the dissolve, W off with a wide ring) is the middle
28 columns, so the walk-in now ends where the hero is drawn (step 4's snap is gone) and the spell-7 burst is centred
on him.  `smooth.c`'s `pos_of` accepts the whole ring (`view_cols + 3`).  One step-2 slip fixed on the way: the
half-way swing picture's shots (`draw_shots_mid`) were placed `lo` columns left of their cell in the wide views.

**Rows.**  Activity is by column, so the extra rows were already live; three row rules of the sim still meant the
original window's 18 rows.  With E > 0 they mean the zoom-out 2 picture's rows -5 .. 22 (`view_row0` /
`view_rows`, physics.h), whatever the zoom level: the spawn band's row test (953B: refused within 2 rows above and 4
below the view), the shots' row kill (8388: a shot leaving the view's rows dies, as one leaving the window does) and
the 315C cell animation (now 62 x 28 cells, row-major from row -5).  E 0 is unchanged.

**W mid-cavern: next map entry** (step 5; superseded by 8.5, which applies it at once).  The ring is fixed per map
(every ring column in the game -- camera, records, shots, fixtures, arches -- is in its geometry), so step 5 had `W` set
the request (`wide_sim_e` in main.c: 17 with the wide view on in MCGA, else 0; `ZEL_RING_EXTRA` still overrides it) and
the next `game_place` apply it: a door, a cave mouth, a death's restart, a state load's re-entry.  Until then the view
showed what the ring had: W on in an E 0 cavern was step 2's view (zoom-out 2 shades 13 columns a side).

**Boss rooms, saves, the engine paths.**  Boss maps and rooms keep E 0 (section 3), so entering one from a wide
cavern is a map entry to the original ring and the room is drawn in the 320 frame as before; leaving it re-enters a
cavern at the requested E.  A state saved in a boss room is version 1 (E 0) and loads in a wide run; a state saved in
a wide cavern is version 2 (8.3) and loads with its E (an interactive run then re-lays it out for the E it asks for,
8.5).  `--trace`, `--headless`, `--screenshot` and the harness force the
wide view off, so they run E 0; `ZEL_RING_EXTRA` with `--trace` is still forced to 0.

**Tests** (`make test` 2905 assertions).  `test_combat` `wide ai`: every class of all 8 AI overlays on a flat map,
the hero standing.  (1) Placed 6 columns either side of the hero, each plays frame for frame the same at E 0 and E 17
(position, facing, phase, HP, its shots in map coordinates; 60 frames, cut where the E 0 run reaches its ring's edge):
every hero-relative constant really is on `hero_rcol(g)`.  (2) Placed 22 columns away (outside the original ring,
inside the wide view) it acts at E 17 whenever its class acts 14 columns away at E 0 -- all overlays pass; in the
extra columns enemies moved in 44 of the 78 placements and shot in 16 (6 of the 8 overlays fire there: EAI1 has no
shooter and EAI4's did not fire in this setup at any distance) -- and at E 0 it stays dormant and untouched.  `test_physics` `wide edges`: MP10's
door arches placed at ring columns 2, 4, `ring_w - 1`, `ring_w + 1`, `ring_w + 3` at E 0 and 17 (every arch cell
inside the ring is the template's, nothing wraps to the other edge), and its moving C platforms started at ring
column 1 and `ring_w - 4` and run 40 frames (they move, their cells are where the record says whenever on the ring,
no copy is left behind by the 81BE erase); `wide anim`: one cavern-5 water step changes exactly the 28 x 18 window
at E 0 and the 62 x 28 view at E 17; `wide rule`: the clamp, MP84 11, MP62 16.  `test_smooth` `wide ring`: at E 0,
11 and 17 every zoom level shows ring column 4 + E + (view cell - lo) and the map past the ring (none at 17, 2 a side
at 11, 13 at 0), the live span is exactly the ring, the 320 frame is the middle 28 columns, E 0's and E 17's normal
views of the same hero position are byte-identical, and `pos_of` reaches the whole ring.

**Verified** on a droplet against `main` (2a92d52):
* W off: the port's `--trace` of all 85 scenarios with their PNGs (50680) byte-identical (`cmp`, `trace_eq.py`), and
  the same with `ZEL_RING_EXTRA=0`; `make test` 2905 / 14 binaries; `make verify` green.
* E 17 (a droplet-only build that lets `--trace` take `ZEL_RING_EXTRA` and composes the wide picture at all four zoom
  levels every frame), ASan + UBSan, all 85 scenarios: no sanitizer report.  The same build checked for pop-in in the
  zoom-out 2 view (an object drawn this frame well inside the picture that was not drawn the frame before): none from
  a respawn or a scroll; the flagged lines were records created next to the hero (drops of a kill) and, in the boss
  rooms (E 0), the bosses' own parts.
* Boss rooms: `state_roundtrip.sh` at E 17 on crab_fight and paguro_return: every state saved in the boss room (CRAB,
  ZEL2) reloads and replays the rest of the run identically, including the way out into a wide cavern and back to
  town; states saved in a wide cavern are version 2 and refused by `--trace`, by design.  (The `music_*` fields
  differ after any reload on `main` too: not this step.)
* Pictures of 9 caverns at every zoom level with the wide sim, a frame-by-frame walk in zoom-out 2, and the web build
  (emsdk 3.1.64) in headless Chrome in MP10 at zoom-out 2 / normal / zoom-out 1, no console errors.

**Known gaps.**  (1) Aggro ranges are the original's (2.1 row 5, step 8): an enemy 20 columns out patrols and shoots
straight ahead but only chases from its old reach.  (2) MP84 runs E 11 and MP62 E 16, so their zoom-out 2 shows 2 /
0 columns of scenery and the hidden spawn margin is partly inside the picture there.  (3) `W` mid-cavern applies at
the next map entry (fixed by 8.5).  (4) Shots in the half-way swing picture above the window's top row are not redrawn (cosmetic,
one half-frame).  (5) The town, the boss rooms and the 320 screens are unchanged (steps 7, 9).

### 8.5 The relayout: W and state loads take effect at once (issue #126)

**The report.**  Playing the web build (web-v0.19.0) with the wide view and zoom-out 2: *"the further zoomout still doesn't
show enemies"*.  **The cause** (measured on a droplet): a cavern entered fresh with W on is fine -- every cavern map's
enemies are alive in the map's record table at load (no cavern relies on the respawn band to populate it: no record
starts dead with a home column), and `enemies_update` makes every one within the 70-column ring live from the first frame: MP20 averages 7.3 enemies inside the original window
and 8.3 outside it per frame, MP40 2.9 / 9.6, MP81 10.6 / 9.3).  What was empty was a cavern whose ring was still E 0:
**a realtime state load keeps the E it was saved with** (a state saved with the wide view off, or before step 5, is
version 1, E 0) and **W pressed mid-cavern waited for the next map entry**.  The player, who uses quick save / load a
lot, was mostly playing E 0 rings: zoom-out 2 then shows 13 columns a side of map scenery, shaded a quarter, with
nothing simulated in them -- no enemies.  Reproduced natively (Xvfb, `ZEL_PRESENT_DUMP`): Helada's MP40 entered from a
state saved at E 0, quick-loaded into a wide zoom-out 2 run, shows no enemy past the original ring; after the fix the
same load shows the slime and the two shell crawlers out to the right, live (`~/sessions/zeliard/shots/wide-enemies/`).

**The fix: `game_relayout(g, e)`** (physics.c) re-lays the live cavern state out for a ring of the requested E, and
`game_wide_sync(g)` calls it when the map the hero is on runs another E than the request gives it (`game_wide_for_map`).
The front end calls `game_wide_sync` at the frame boundary (main.c `state_frame_done`: after any queued state save or
load, the same point a state load resumes from), so it covers both a state load whose E is not the requested one and a W
press (the toggle only sets the request; the ring follows at the end of that frame).  The relayout keeps the game state
and only changes its geometry, with d = E new - E old:
* the hero stays on his map cell: `hero_scr_col` (and the drawn / blade bookkeeping columns) move by +d, `scroll_col` by
  -d, so `scroll_col + ring column` is the same map column for every column both rings have;
* those columns are copied as they are, ring and `bg_ring` (markers, the cells under fixtures, animated cells, arches);
* the other columns come in from the map as a scrolled-in column does (`ring_put_column`), and the live records
  standing in them get their markers, here with the cell under the marker saved in `under_sprite` (a scroll's
  6771/68FF leaves the old one; with up to 34 columns arriving at once that would punch holes in the background);
* every live record's `rcol` is recomputed; one past a shrinking ring's edges goes dormant, as one scrolled out does;
* shots, their drawn columns and the shot pictures move by d; one past the new ring's edges dies (col 0, as 8379 kills
  one leaving the window);
* the fixtures that reach a new column and the door arches are drawn at once (they are redrawn every frame anyway), so
  a picture rendered before the next step (paused) is whole.
It is a function of the state and E only, so it is deterministic.  Not run in a town (the next cavern entry takes the
request), a boss map or room (E 0 by rule on both sides), while a screen owns the loop (status, the Tear) or during the
walk-in (the entry has just taken the request; the records are not on the ring yet).  While paused the game does not
step, so a W pressed then is applied when it steps again.  The OSD now just says *WIDE ON* / *WIDE OFF*.

Re-entering the map at the requested E (`game_place` at the hero's cell) was the other candidate: simpler, but it
resets every record to the map's (killed enemies back), the fixtures, the shots and the hero's motion, so a quick load
would not give the moment that was saved.  The relayout keeps all of it.

**Wide off is untouched.**  The engine paths ask for E 0 and run E 0, so `game_wide_sync` never changes anything there
and `--trace` never calls it: the port's traces of all 85 scenarios with their 50680 PNGs are byte-identical to `main`'s
(0e6c884).  **Tests** (`test_playthrough` `state_wide_relayout`, 20 assertions): MP20 entered at E 0 and re-laid out
for 17 -- the hero keeps his map cell, the old 36 columns are the new ring's middle byte for byte (ring and bg), the new
columns hold the map plus markers / arches / fixtures, every live record has its marker, 6 enemies are live outside the
original ring at once, the shots keep their map columns -- and back to 0 gives the original ring, bg and camera byte for
byte; an E 0 state loaded into an E 17 run and synced keeps 6 enemies live outside the original ring for 60 frames
(5 of them moved), twice with the same fingerprint; E 17 -> 0 keeps the middle 36 columns and the game runs on; no
relayout during the walk-in.  Clean under ASan + UBSan (the test and the interactive load / W runs).

