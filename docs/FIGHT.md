# fight.bin — cavern physics, collision and combat spec

Source: `src/fight.c` (hand-cleaned from ZELRES2[0] = fight.bin, loaded at
BASE:6000). Every number below is traceable to an instruction address in
fight.bin unless marked *uncertain*. Companion tables: `docs/STATE_PAGE.md`.

**Correction to ARCHITECTURE.md:** the 24-byte list in cell 0 of every MPPx
tileset bank (arena:8000, read by `6DF3`) is the list of **passable** cells,
not solid ones. `6DF3` returns ZF=1 when the value is found and every caller
treats ZF=1 as "free" (jump `6579 jnz blocked`, walk `66D2 stc / jz continue`,
floor `6B9A stc / jz no-floor`). Data agrees: mpp1's list is
`{0,1,2,8,9,A,B,C,F,10..19}` — it contains 0 (empty) and not 6 (the rock
wall that fills mp10). Cell 0 also holds five more lists (see §3).

## 1. Time: ticks and frames

* Timer: ZELIARD.EXE reprograms PIT channel 0 to divisor 0x13B1 (`ZELIARD:02BF`)
  → **236.7 Hz ticks**. STICK's INT 8 (`0250`) calls the sound and music
  drivers every tick, polls input every 5th tick, increments `FF1A` (byte),
  `FF1B`/`FF50` (words) every tick and chains to the BIOS every 13th tick.
* A game frame (`6F9B`) renders, then busy-waits `FF1A >= 2*speed` (`7125`)
  for the mid-frame sprite pass and `FF1A >= 4*speed` (`7179`) before zeroing
  `FF1A` (`717F`). `speed` = `FF33`, **default 5** (`ZELIARD:0173`), user
  adjustable to 10−digit (kernel `07DB..07F9`).  
  → default frame period = 20 ticks = **84.5 ms (≈11.8 fps)**; range 4..40
  ticks. All speeds below are per frame.
* During the wait the kernel idle services `[110]..[118]` run (F-key menus,
  speed change) and `[11E]` polls the quit key.
* Input is read through `INT 61h` (STICK `05FD`): AL = direction bits
  (1 up, 2 down, 4 left, 8 right; keyboard `FF17` OR joystick), AH = buttons
  (bit0 sword, bit1 magic). Edge-triggered button presses are `FF1D`/`FF1E`
  (set by the kernel, cleared by fight.bin when consumed).

## 2. Coordinates and buffers

| Thing | Where | Notes |
|---|---|---|
| Map | `C000` header + column-major RLE stream | see ARCHITECTURE.md; width `[C002]` cells, 64 rows, wraps horizontally |
| Ring | `E000`, 36 cols × 64 rows, stride 0x24 | ring column 0 = map column `scroll_col` (`[0x80]`); rows wrap mod 64 (`6D82/6D8E` wrap the whole 0x900 buffer, so pointer arithmetic is linear inside it) |
| Window | `win` = `[FF31]` = `&ring[scroll_row][0]` (`6CE0`) | screen shows ring columns 4..31 × rows scroll_row..+18 (28×19 cells = 224×152 px) |
| Screen copy | `E900`, 28×19 | 0xFD force redraw (`73B3` fills it), 0xFF hero, 0xFC/0xFE message box (`7210`), 0xFE also every animated cell (below) |
| Hero | `hero_scr_col` `[0x83]`, `hero_scr_row` `[0x84]` | top-left of a 3×3-cell (24×24 px) sprite, drawn at pixel (col*8, row*8) (gfmcga `42F7`). Ring cell of the top-left = `win + row*0x24 + col + 4` (`6DB1`) |
| Hero map position | column `scroll_col + hero_scr_col + 4`, row `(scroll_row + hero_scr_row) & 63` = `FF35` (`7007`) | |

The hero never moves on screen while walking: every step scrolls the world
one column (`66F8` / `68A0`), and the vertical motion scrolls one row
(`6621` / `6B2E`) except while the jump's rise is being undone. The hero's
screen column is pulled back toward **12** (`6FF9`; boss rooms: the AI's
`[[A002]+7]`) and its screen row toward `hero_home_row` (`9F00`, = the map's
row bias `[C016]`, 10 in normal caverns) one cell per frame while grounded
(`6FAC`). A port can simply keep a camera that centres the hero on column 12 /
row 10 and applies the same one-cell-per-frame catch-up.

**Cell animation (gfmcga `302C`, the `[3000]` draw at `710F`).** It starts with
`inc byte [4FFF]` (a gfmcga counter: 0 when the driver is loaded over town.bin's,
0 after the fade-in redraw `[3012]`/4192 at a boss map start `625B` and after a boss
`7395`, `letter & 7` after a cavern door `7BBF/7BF5` `[301E]`, 0 after a spell
`895E` `[3018]`).  Every visible cell (18 rows from `[82]`, ring columns 4..31) that
differs from its `E900` copy and is not a sprite marker goes through `3124`, whose
tail `315C` animates by cavern (`[C012]`): **5** `317E` water 1B↔1C on odd `[4FFF]`;
**6** `319E` 1D→1E→1F→20→1D every frame, but 1D only when `KRN_RANDOM & 3 == 0`
(so the draw itself makes RNG calls, one per visible 1D cell, row-major), 21↔22 every
frame; **7** `31D4` 2C↔2D, and 0E→33→34→35→0E, 0D→36→37→38→0D, 0F→39→3A→3B→0F,
0C↔3C, 10↔3D on odd `[4FFF]`; **8** `3252` 25→26→27→28→25 on odd `[4FFF]`.  The
hook also writes 0xFE into the cell's copy, so an animated cell is redrawn (and
hooked) every frame it is on screen.  The cells it rewrites are ring (BASE) state:
hazard and current tests and the AIs see them.  Port: `enemy.c cell_anim`, traced
as `gf_frame`.

**Ghost cells (#112): none found for boss parts.**  A plain cell is repainted when its ring byte
differs from its `E900` copy (pass 2, `30CB..`); every sprite cell, hero cell and animated cell leaves
a 0xFE/0xFF sentinel in the copy (`3468/34E3/33E3/3363`, `747C`), so a cell a sprite has left always
mismatches next frame and is repainted.  Erasures made after the scan (blade block `7136`, shots
`83F3`) are conditional on `E900 < 0xFC` and only skip cells a sprite has just recomposed.  The port's
full redraw is therefore equivalent for boss parts.  The "stale Jashiin foot cell" seen while making
`jashiin_damage` was the crouch patch (`A6F1`) written to the wrong columns: with the old patch the
oracle has the foot cell in row 8 of columns 0/1 and the port a stray one at columns 2/3 (frame 506,
94 px, fields `obj[1..]` differ); fixed in 3cb7ca0.  A ring scan of 20+ fuzzed tails found no marker
that the port leaves undrawn.

Scrolling is cell-granular: **8 px per step, no sub-cell positions anywhere**.

## 3. Cell classification (tileset bank cell 0, arena:8000)

| Offset | Entries | Meaning | Reader |
|---|---|---|---|
| 8000 | 24 | passable cell values (walkable/air) | `6DF3` |
| 8018 | 4 (0 ends) | conveyor: pushes hero **left** | `6BC4` (DL=2) |
| 801C | 4 | conveyor: pushes hero **right** | `6BC4` (DL=1) |
| 8020 | 4 | hazard (damage every frame) | `73C0` |
| 8024 | 4 | updraft (lifts 1 row per loop) | `76F6` CL=0 |
| 8028 | 4 | current: pushes 2 cells/frame left; one-way wall except in cavern 7 (#87) | `76F6` CL=1 |
| 802C | 4 | current: pushes 2 cells/frame right | `76F6` CL=2 |

Cell-value classes used by the collision tests:

| Test | Address | Passable when |
|---|---|---|
| `passable_wall` (head row, vertical probes, wall-unstick, door/ledge checks) | `6DE5` | value ≥ 0x40 (any DCHR fixture/item, any sprite marker) **or** in the 8000 list.  Third arm (`6E07`), omitted here before: once the 24-entry scan misses, a value with bit 7 set is passable **unless** `(al & 0x9F)` is `0x90` or `0x91`.  Only observable for sprite markers at object indices 0x10/0x11, which no map places under the hero's head |
| `passable_body` (feet rows when walking, floor under feet) | `6E1B` | value ≥ 0x49 **or** in the list. So DCHR 0x40..0x48 (elevator cells 40-42, gate fixtures 43-48) are solid to the body and can be stood on |
| `passable_shot` (projectiles) | `6DEC` | same as body |
| AI `cell_passable_ai` (vec 23) | `94E1` | cells < 0x49 passable iff in the list; 0x49..0x7F pass; ≥ 0x80 (sprite markers) block — verified in docs/ENEMIES.md |
| ladder | `6BBD` | value 1 or 2 |
| door column | `7A8C` | value 0x4A (DCHR cell 10) |
| sprite marker | bit 7 | `6DCB` returns the object's `type` byte instead; `type & 0x80` = solid to the hero |

## 4. Hero geometry

The sprite is 3×3 cells but the **solid body is the middle column only**
(8 px wide × 24 px tall). Consequences (all in `66A5`/`684C`/`6B76`):

* Walking left tests the hero's own *left* column (the body moves into it);
  walking right tests the *right* column. Test order for moving left:
  1. sprites at ring col−1, rows −1..+2: an object with `type&0x80` blocks;
  2. (not crouching) head cell (row 0, col 0): `passable_wall`; outside cavern 7
     a CURRENT_R cell here or below blocks (`67A3` skips the test when `[C012]` is 7);
  3. rows +1, +2 of col 0: `passable_body`;
  4. else scroll. Mirror for right with col +2.
* Crouching (`FF38`) skips the head-row test → the hero can walk through
  2-cell-high gaps while crouched.
* Floor (`6B76`): the cell on row +3 (below the feet) under col +1 (body) —
  solid sprite (`type&0x80`) under col+1 or col+0 also counts. If the body
  cell below is open and the hero is **moving** (`hero_anim != 0x80`), he
  still stands when both col+0 and col+2 below are solid (walks over a 1-cell
  hole); an idle hero drops into it.
* Above-head probe for jumping: (row −1, col +1) `passable_wall` (`656E`).
* Ladder probes: mount = (row 0, col +1) (`65C8`); grab while falling =
  (row +2, col +1) (`699D`); descend = (row +3, col +1) (`6ADC`); stay on
  ladder = (row 0, col +1) or (row +1, col +1) (`630C`/`6312`).
* Conveyor probe: (row +2, col +1) (`6A6F`). Updraft/current probes: col +1
  rows +2, +1, 0 (`76A1`). Ice-slide stop probe: (row +3, col +1) in
  0x40..0x48 (`64E0`).
* Hazard probe: all 9 cells (6 when crouching) + (row +3, col +1) unless on a
  ladder (`74AD..74EC`).

## 5. Movement

### Horizontal
* **1 cell (8 px) per frame** while left/right is held (`663E`/`67C6` →
  `66A5`/`684C`). Pressing the opposite direction first turns the hero
  (`6824`, one frame, no movement). No acceleration.
* Facing: `[0xC2]` bit0 = facing **left**; bit1 = walking.
* Ice (cavern 4 unless Ruzeria shoes `[0x9E]==4`, `6D9A`): steps in one
  direction are counted (`9F21`); when the direction changes or input stops,
  the hero slides `min(steps/2, 10)` more cells, one per frame (`6508`,
  `64BB`), unless standing on a DCHR 0x40..0x48 cell. Jumping refills the
  slide counter (`6545`, capped 10).
* Conveyors (`6A67`): while the (row+2,col+1) cell is in list 8018/801C the
  hero is pushed 1 cell every 4th frame (`6A8B`) unless walking against it;
  for `max_rise/2` frames (1, or 2 with Feruza shoes) right after a jump
  start the push is 1 cell **every** frame (`9F0C`, skipped with Silkarn
  shoes `[0x9E]==3`). Walking flag is cleared; walking **against** the belt is
  refused — `67DA` (inside `67C6`, walk right) is `cmp byte [0xff42],2 / jz`, and
  `[FF42] == 2` is what `6BC4` sets for the `8018` list, which `6A9F` turns into a
  push *left*.  Combined with the "unless walking against it" clause above, a hero
  holding uphill stands still: a treadmill.  (An earlier revision said *with*.)
  `695A` also returns before calling `6A67` whenever `[FF3D] & 0x80` (rising), so
  `[FF42]` keeps the last grounded frame's value for the whole of a jump — which is
  why jumping *up* a left-pushing scree slope (MP20 (189,0), MP21 (37,26)) gains one
  column instead of three.
* Currents (lists 8028/802C, `7699`): the hero is pushed 2 cells per
  frame (`76F0`/`76EA`: `66A5`/`684C` twice), then the frame **carries on and
  renders**: `76C2`'s two `pop ax` drop `76B8`'s return address and the
  loop's `push cx` (`76AA`), so the handler's `ret` lands at `6FAC`. (An
  earlier revision read them as two return addresses and the frame as
  aborted; the port then spun forever, unrendered, with a hero pushed into a
  wall — #60.) Updraft (8024): 2 rows up per frame (`76D4`: `6621` twice),
  gravity and knockback disabled (`9F15`).

### Vertical
* **Rise:** while "up" is held, 1 row per frame, up to `max_rise` rows =
  **2** (4 with Feruza shoes `[0x9E]==1`, `6F9B`). Blocked by a solid cell
  above the head. `vstate = 0xFF` during the rise; gravity is off (`6962`).
  The world scrolls down while `hero_scr_row < 7`, otherwise the hero moves
  up on screen (`6596`).
* Releasing "up" (or reaching the limit / a ceiling) ends the rise at once →
  `vstate = 0x7F` (falling). Variable jump height 1..2 rows.
* Diagonal jump (up+left / up+right, `6634`/`67BC`): rise + walk in the same
  frame, and one extra step the frame the rise ends (`636F`).
* **Fall:** 1 row per frame, no acceleration (`6978`). The first rows fallen
  undo the on-screen rise (`hero_scr_row++`), then the world scrolls. While
  falling the input handler is skipped (`698D` pops its return) except for
  *air control*: keep walking in the facing direction if the jump started
  while walking; pressing the opposite direction turns around and steps onto
  a ledge if the cell diagonally below is solid (`69E6..6A64`); with the
  walking flag clear, left/right only moves the hero if that ledge exists.
  Walking off an edge carries one extra step (`69CB`).
* Falling onto a ladder cell (row+2, col+1) grabs it unless walking (`69A8`).
* **Landing** (`6B41`): `vstate = 0`, input skipped that frame; a fall of
  ≥2 rows lands crouched (`6B6A`, released after 2 frames by `62B5`).
* **Crouch:** "down" on the ground (`6AF9`); cleared 2 frames after the key
  is released. Lowers the sword origin by one row (`6F2B`) and removes the
  head row from hazard/contact/wall tests.
* **Cavern layout, and the post-boss reward.** The `mpNd` boss rooms are entered
  through the map's **locked** door (MP10's at (26,15) — which is why MP10's header
  start is (26,16); MP20's at (171,54)) and left through the door `72F1` creates on
  the hero's column, which lands on a shelf nothing else reaches.  The conveyor
  "staircases" are one-way slopes by design, and the shelf carries a **second door
  back into the room** — which is how the reward is collected.
* **The boss reward needs a second visit** (this is deliberate, not a quirk).  `72F1`'s
  poke list installs a post-boss object list holding one **Key** (`type & 0x1F == 0x16`)
  *and* lifts its row out of reach — MP1D's `.mdt` has it at row 16, two above the floor
  at 18, and the third poke moves it to row 5 — so it cannot be taken on the way out.
  The list's last poke sets the room's **boss-defeated story flag**, and the room's own
  `[C00C]` list keys off it: on the next load the Key is back on the floor, `[C00A]`
  points one record earlier so the room has two doors, and `[C20A]` clears bit 7 of the
  level record — it is no longer a boss room.  So the intended sequence is: kill the
  boss, leave by `72F1`'s door onto the shelf, come straight back in through the door
  beside it, take the Key, and use it on the next locked door (MP10 (128,32)→Satono,
  MP20 (205,47)→MP30, MP31 (188,20)).  Two further `[C00C]` records retire the item once
  taken and stop the Tear cutscene replaying.  Identical in MP2D/MP3D/MP5D/MP6D/MP8D
  (reward rows 13/13/13/5/0); MP4D/MP73/MP7D/MPA0 carry no reward and no such poke.
* **Fixture clearance is not symmetric.** Going down, `8024` checks three cells one
  row below for empty plus one cell down-and-left for sprites; going **up**, `80A9`
  checks three cells one row above for empty **and three cells two rows above for
  sprites**.  `7FDC` and `8074` do not share a test.
* **A fixture-C platform sitting on its own `lim_l`/`lim_r`** is never travelling the
  way that would carry it past the limit: `82A6`/`82AB` reverse on the column just
  *moved to*, so two of the four (column, direction) states at a limit never occur.
* **MP10's boss corridor** is sealed left by the block at columns 119-122 and
  right by a conveyor staircase pushing right (`walk_left` refuses while
  `conveyor == 1`, and `gravity` skips `conveyor_check` while `vstate & 0x80`),
  so the only ways in are the locked door at (26,15) and the exit door that
  `72F1` creates after the boss.
* **Ladders:** "up" with a ladder at (row 0,col+1) mounts; each frame "up" is
  held the hero climbs 1 row per *rendered* frame — each climbed row calls
  `frame()` (`65F9..661F`); per `hero_input` call it is 1 row, then 2,2,2…
  until `hero_anim` is odd (verified by the port's ladder tests, port/test_physics.c).
  "down" with a ladder below the feet descends the same way (`6B04`). On a
  ladder the main loop runs `62DB` (no gravity, no sword), and the hero drops
  off when neither (row 0,col+1) nor (row+1,col+1) is a ladder, when "down"
  is pressed with no ladder below (`6AE7`), or when hit (`6488`).
* **Wall unstick** (`63DA`, the frame after landing): if both head-row
  cells are solid, push the hero right if (row+1,col+2) is open, else left.
* **Fixture order per frame**: `7016` 81AE walks list C (`[C008]`, platforms,
  cells 0x46-0x48) erasing, moving and drawing one record at a time; the erase
  (`831F` on the *rightmost* cell) also clears a platform hanging over a ring
  edge and writes 0, not the map cell. `7019` 7FB1 (A, `[C004]`) and `701C` 8163
  (B, `[C006]`) only draw (fully on the ring, `82F8`); a move erases its old row,
  cell by cell writing the fixture cell into the new row and **0** into the old one
  (`8054`/`805D`, `80DC`/`80E5` → `8352`, which writes under a sprite marker
  instead), not the map cell.
* **Doors** (`7A83`→`7B25`): the door cell is looked for at col−1, col, col+1 of the
  row above, in that order; a door beside the hero that he faces (`7AAA` col−1 /
  `7A9E` col+1) takes `pop ax / jmp 66A5` (`684C`), the bare scroll, not the walk
  `663E`/`67C6` (no walk frame, no `[9F22]`, no WALKING bit).  Once a record matches,
  `7AF6 pop ax` drops jump_up's return, so every `ret` below leaves jump_up.  A
  locked door with a Key: `7E15` spends it (`[98]`/`[99]`−1, sound 0x15, letter |= 0x80,
  `[flag] |= mask`) and returns CF clear, `7B02 ret`: **no message and no pose reset**
  (the 7B03 `[E7]=80`, `[9F21]=0` and "Can't open this door." are the no-key path's).
  Before the next map loads, shots are dropped (`83DB`),
  the hero state reset (`7E5B`) and **one more cavern frame** is run (`7B41 call
  708F`, the frame tail: draw, 717F boundary); `[C3]` = letter & 0x40 (`7B64`)
  then picks the walk-in side, for a town too (`7C6E`: set → `[C2] |= 1`).
  `[C4]` = record +4, | 0x80 for a town (`7B6D..7B79`); a cavern door then sets
  `[FF3A]=0`, `[9EF5]=FF` (`7C02`/`7C07`).  Only bit 0 of `[C2]` is the door's: the
  walk-in writes nothing else (`7C75`/`7CB4`).  A door does **not** clear fight.bin's
  locals: `[9F07]` (fixture_anim) and the rest carry over.
* **Up is one bit for five jobs** (`6343` → `6537` jump_up): a lone Up runs door_check
  (`7A83`), then the elevator (`8074`), then ladder_mount (`65C5`), then rise (`6545`);
  the first three return early when they act, and only rise makes a jump.  Up with
  Left / Right skips all of them (jump_left / jump_right), Up with Down matches no jump
  case (the combo's upward slash, `6ED6`).  The port's Modern controls (#154,
  `Game.modern_jump`, off in every trace) split the bit: a separate JUMP input is the
  original's Up for rise and the jump-walks, and a lone Up runs only the first three
  (`physics.c` `up_without_jump`); see port/README.md *Modern controls*.
* **Way in from town** (`[6002]` = `79DC`, town.bin `6FF8`): zeroes the locals
  `9EED..9F2C` (`79E7..79F4`, 0x40 bytes: crouch_release, regen_tick, prev_facing,
  fixture_anim, ...), `[9EF5]`/`[9EFE]`/`[9EFF]` = FF, `7E5B`, the four orb slots FF,
  `[FF3A]=0`.  fight.bin is parked, not reloaded, across a town visit, so without this
  the last cavern's values would come back in.  `[C2]` is the town's byte (bit 1 included).
* **Elevators** (fixture list A, DCHR cells 0x40-0x42): "down" while standing
  on one moves the platform and the hero one row down if the 3 cells under it
  are empty (`7FDC/8024`); "up" moves it up (`8074`); standing on it follows
  its motion (`818E`).  When "down" is refused (`8009`), the cell that stopped it
  (SI is left on it: the down-left sprite test or the first non-empty cell below) is
  read through `6DCB`: a live sprite (type & 0x60 == 0) not already stunned (`+5 & 0x20`)
  gets `+5 = (+5 | 0x40) & 0xE0`, a pending hit with source 0 (the stomp's damage) —
  pressing an elevator onto a frog kills it.  B gates (`818E → 8024`, `81A8`) and
  "up" (`80AF`) have no such hit.

## 6. Combat

### The two purses (`916B` gold, `917C` almas)

```
916B  add [0x86],ax / adc byte [0x85],0 / call [cs:0x2016]   -> GOLD  [85..87]
917C  add [0x8b],ax / jnc / mov word [0x8b],0xffff
                    / call [cs:0x2014]                       -> ALMAS [8B] (saturates)
```
Only the **treasure box** pays gold (`8F4A/8F56/8F68/8F74` all `jmp 916B`).  Every
**coin** — item states 0x14/0x15/0x1B at `8FCC/8FD9/8FE2` — and the **boss award**
(`71F2`, from `[[A002]+9]`) call `917C` and pay 1/10/100 **almas**.  That is the game's
economy: caverns drop almas and the town bank exchanges them for gold (docs/TOWN.md).

### Sword input (`6E3B`, needs `[0x92] != 0`)
* Button-1 edge, not already attacking/casting → `attacking = 0xFF`
  (`6F01`), `attack_type` = **1 (upward slash)** if "up" is held or, outside
  boss rooms, if any hittable enemy sprite is in the 4×8 block rows −4..−1, cols −3..+4 relative to the hero's top-left
  (`6EA0..6ED4`); otherwise **0 (slash)**. Sound 3.  The hittable test is
  `spr && !(type & 0x60) && !(flags & 0x10)` (`6EB4..6EC3`) — i.e. not
  sword-immune, not harmless, and not the second record of a tall enemy; note
  it does **not** exclude items (`type & 0x10`) (port/combat.c had
  `!(type & 0x70)`; fixed).  Both swing kinds end at `6EF7`, which clears **both**
  edges `FF1D` and `FF1E`; a new swing also waits while `[FF3C]` (casting) is set
  (`6E91`).
* Button-1 **held** + "down" while airborne and not on a conveyor →
  `attack_type = 2` (down-thrust), sound 4 once (`6E5C`).
* **Swing cadence and repeated presses** (oracle, `tests/scenarios/pulse_{sword,up,combo}.zs`: 1 on / 1, 2, 3
  off, plain, Up, Up+Down; all clean).  At the frame boundary a slash shows `attacking` for 3 frames and an
  upward slash for 2 (7 and 5 steps of two per frame; the step that ends it runs in the frame after the last
  one shown, and `6E81` has already run with `attacking` set).  A press during a swing latches `FF1D`, which
  stays until `6EF7` consumes it: it never shortens the swing, and the next swing starts on the next frame.
  Back to back that is `1110` (a slash, 4 frames) or `110` (an upward slash, 3 frames) repeating, whatever
  the press rhythm, as long as one press arrives within each swing.
* The renderer runs the swing: it increments `FF46` each frame and clears
  `attacking` when done (gfmcga `3E45`, `3F1A`); `FF44` is its frame flag.
* **Two blade pictures a frame (sword-frame; oracle, `tests/scenarios/sword_frames.zs`, `ORACLE_SWORDLOG`).**  The "7 or 5 steps
  of two per frame" are two `[3006]` (`3E34`) calls, and each draws a picture: the frame is *logic, `703C` erase, `7047` step
  1 (draw), `70D4`/`710F` hero and cell pass, wait `712D` until `[FF1A]` = 2*speed, `7136` erase, `7147` step 2 (draw), wait
  `7179` until 4*speed, `717F`*.  The blade drawn at `7047` stays on the screen until `7136`, half a frame (42 ms at speed 5:
  `[FF1A]` 0..10 at 236.7 Hz), and the one from `7147` until the next frame's `703C`; the `717F` boundary, which is where the
  harness and the old port looked, only ever holds the second.  A slash is six pictures, frame `[FF46]-1` = 0..5 (each ~42 ms;
  4 and 5 are the same drawing), the boundary sees 1, 3, 5; an upward slash is four (0..3, boundary 1, 3); the thrust two
  (2, 3; boundary 3).  The first step's blade is at the hero's *previous* cell (`[4FED]`, the hero is drawn after it), the
  second's at the current one.  Everything the frame draws before `712D` is in the first picture (the potion's LIFE `70D9`,
  the hero, the enemies and death sparks `710F`/`7119`); what comes after the wait is not: `7136`'s erase, the shots (`8366`)
  and spell sprites (`896E`), `7147`'s blade.  The shots of the *previous* frame are still there, since their erase (`83F3`)
  is part of `8366`: a shot cell stays on the screen at its old place until something writes over it, which `302C`'s cell pass
  does when the shadow at `E900` differs from the ring (a different or animated cell, a sprite's 2x2 block or a cell a sprite
  held the frame before) and the hero's draw does over its 3x3 cells (`render_sprite_cell`, `draw_shots_mid`).  The oracle writes it as
  `side_<f>_<k>_w712D.png` (`712D`'s exit while `[FF43]` is set); `sword_frames` diffs it.  The port used to present one picture
  a frame (the second) for the whole 84 ms: the player saw 3 of the 6 blade pictures, each twice as long as the original's
  ("the swing goes too fast / misses a frame").  Now `present()` (main.c) shows the first-step picture for half the frame and
  then the second (native and web, smooth mode too; `Game.mid_pic`, `render.c`), and under `--trace` writes the same side picture.

### Blade shape and hit application (`6F07`, every rendered frame while attacking)
Origin = 4 rows above the hero's top-left (3 when crouching). The shape is a
list of cell steps from the current sword block (kernel mode-4 block
`#sword` relocated to arena:B000; word index `((attack_var | facing<<4) +
{0,6,10}) & 0xFE`), i.e. per facing: pointers 0-2 = slash frames (0-1, 2-3,
4), 3-4 = upward slash frames, 5 = thrust; left-facing uses pointers 8-13
(their own lists, see below).
Decoded from `sword.grp` (ZELRES2[26]) section 0, cells relative to the hero's
top-left (row, col), facing right:

```
slash f0-1: (-2,-2)(-2,-1)(-1,-2)(-1,-1)(-1,0)(0,-2)(0,-1)(0,0)(0,1)(1,-2)(1,-1)(1,0)(1,1)   wind-up behind
slash f2-3: rows 0..1 × cols -1..+4                                                          reach: 2 cells past the sprite (16 px)
slash f4  : rows 0..1 × cols +1..+4
up    f0-1: (-2,-1..1) (-1,-2..1) (0,-2..2)
up    f2-3: (-2,1..3) (-1,1..4) (0,1..4) (1,1..4) (2,1..4) (3,2..3)
thrust    : (0,1..2) (1,0..2) (2,0..2) (3,0..2)                                              1 row below the feet
```
The section-to-sword mapping is **certain** — kernel `0x0BA0` maps sword `[0x92]`
1-3 → section 0, 4-5 → section 1, 6 → section 2.  Sections 1 and 2 extend the slash
to col +5 and the thrust to row +4/+5;
**the left-facing lists are not mirrors** of the right ones (they were
assumed to be, until the oracle disagreed): e.g. section 0 facing left,

```
slash f0-1: (-2,2..3) (-1,1..3) (0,0..3) (1,0..3)
slash f2-3: rows 0..1 × cols -3..+2          slash f4: rows 0..1 × cols -3..0
up    f0-1: (-2,0..2) (-1,-1..2) (0,-1..3)
up    f2-3: (-2,-2..0) (-1,-3..0) (0,-3..0) (1,-3..0) (2,-3..0) (3,-2..-1)
thrust    : (0,-1..0) (1,-1..0) (2,-1..1) (3,-1..1)
```
port/combat.c `SWORD_SHAPE` holds all 3 sections × 12 lists as decoded. Every sprite
marker on a shape cell whose object `type` lacks bit 5 and whose `hit` byte
lacks bit 5 gets `hit = (hit & 0xE0) | 0x40 | 1` (`6F8D`): hit pending,
source 1. The enemy update converts pending→"hit this frame" (bit 5) unless
`type & 0x20` (`8DB9`), and the AI calls vector 26 to take the damage.

### Damage to enemies (`9851`, vector 28, AL = hit source → AH)
| Source | Formula |
|---|---|
| 1 sword | `sword_base[sword-1] + level/2` (`98B8` = 1,2,4,8,32,127), × `(attack_bonus[0xE4]+1)`, cap 255; ×2 and cap for a down-thrust |
| 0 stomp (crouching on an enemy, `8009`) | `level/2 + 1` |
| 9 orb | `min(255, (level+1)*4)` |
| 2..8 magic | `98BE[src-2]` = 2,4,8,16,32,64,255 |

`level` = `[0x8D]` (*name uncertain*, it is the strength term of every formula).
`enemy.hp -= dmg` (`97BD`); if it reaches 0 the enemy is killed: a drop is
rolled from the AI's per-class table `[[A006]+class*2]` (4 entries, index
`rand&3`, always 0 for a down-thrust kill, `97F2..9803`), `exp +=
[A008+class]` (`96C1`), the object gets `type |= 0x68` (dying + immune) and
sound 7 plays if within 19 rows of the window (`96D5`). Dying (`90E6`)
advances every 2nd frame; at phase 3 the object becomes its drop
(`type = 0x70|id`, `flags |= 0x80`, `timer = 4`) or vanishes (id 1 / lower half
of a tall enemy). Sword hits stun: an enemy with `hit & 0x20` cannot be hit
again until its AI clears the bit.

### Damage to the hero
* **Contact** (`751F`, every frame): scan 4 columns (ring col −1..+2) × rows
  −1..+1 (rows 0..+1 when crouching) for sprite markers whose `type` lacks bit
  6; **the two middle columns also look one row further down** when that finds
  nothing (`7568`/`7580` `call 765E`: the feet row). A column stops at its first
  damaging sprite (`7675` adds `[A010 + (type & 0xF)]` (eai1: 5,5,15,8,…) to a
  running total, `stc; ret`): one damage per column however many sprites it
  holds; harmless ones are skipped. Each hit column is flagged. The total is applied once per flagged
  column, through the shield only on the facing side (left columns when facing
  left, `75BA`; right columns when facing right, `75CE`).
* **Shield** (`75E2`): `dmg = (dmg/2) >> ((shield+1)/2)` (shield 1-2: ÷4,
  3-4: ÷8, 5-6: ÷16); `shield_hp -= dmg`, at 0 the shield breaks (`761A`,
  `[0x93]=0`, "Shield broken."). Sound 8 when shielded, 9 otherwise.
* **Projectiles** (`846F`): a shot on one of the hero's rows (all 3; 2 when
  crouching) and on ring col `hero+4+{0,1}` facing right / `+{1,2}` facing
  left is consumed. A shield with the hero facing the shot (dir 0/1/7 = moving
  right vs facing left, dir 3/4/5 vs facing right) blocks it fully at shield
  ≥4, or when the shot's row equals the hero's middle row (dir 0/4), middle−1
  (dir 1-3) or middle+1 (dir 5-7) (`8556..85A3`). Otherwise `hp -= shot.damage`.
* **Knockback** (`6412`, the frame after any hit): 2 cells (`try_move` ×2,
  so walls stop it) away from the hit side; hit on both sides → in the facing
  direction; boss rooms with `9F01` set → always left. A hero on a ladder is
  knocked off it. Then, if there is no floor, one row of fall.
* **Invulnerability: none for the hero.** Contact damage is re-applied every
  frame the sprites overlap (the knockback is what separates them). The only
  latch is the hit flash `FF36` for the renderer.
* **Hazard tiles** (`74A0`): per frame `hazard_damage[cavern-1]` =
  {1,1,4,8,20,20,20,20,20} (`7516`); Pirika shoes (2) immune. Cavern 7 heat:
  15 HP every 64 frames unless shoes 5 (`704F`).
* **Regeneration:** +2 HP every 16 frames of no action (`719E`, `regen_tick`
  reset by jump/walk/down); potions add to `hp_regen_pending`, +8 HP per
  frame (`70E0`). Death at HP 0 (`718C`, unless `[0x7F]`), checked right after
  the frame's 717F boundary: `jmp 98FC`, the rest of that main-loop pass never
  runs. 98FC's own loop then runs whole frames (`6F9B`, which returns right after
  717F while `[E8]` is set): `9929` one frame, plus one per row while the body
  falls (695A's falling/landing exits `pop` their return and land back on 9929);
  `9948` 32 frames (pose `[E7]` 0→1→2 every 8, then 16 with `FF37` set on the odd
  ones); `9993` 30 frames blinking. **63 `717F` frames on flat ground** (oracle,
  tests/scenarios/death_anim.zs); then `99A3`:
  `exp += 127 − 2*level`, **the 24-bit GOLD `[85..87]` is cleared and ALMAS `[8B]` is
  halved** (`98FC`/`99AD`; see docs/TOWN.md §10 for the register names), HP restored,
  back to town.

### Enemy projectiles (`EB80` list, 13 bytes, ≤31 live, spawned by vector 29)
Move 1 cell per frame in one of 8 directions (table `85C2`; 0 = right,
counter-clockwise) or along a byte script (`flags&0x40`, `85F2`); die on a
non-`passable_shot` cell unless `flags&8`, or when `age >= life`. Animation:
cell + (age & {0,1,3,7}[cell>>6]). Drawn only inside the window
(`8366`: ring col 4..0x1F, row within 18 of `scroll_row`).

### Magic (summary; `87B0`, `8AAD`, `896E`)
Button 2 starts a cast (`casting`, 6 frames); 2 frames in, one charge of
`magic_count[sel-1]` is consumed and the spell's `EB15` records are filled
(`883F` table by spell 1..7: single bolt ×4, 4-sprite rain, 3-way spread).
Bolts move 2 cells/frame in their facing (`8BD0`), live 5/10/12 frames and hit
every sprite in the 3×3 around them with source `sel+1` (`8C4F`); spell 7 hits
every sprite in the window (`8918`). Orbs (`EB60`, 4 × 7 bytes): orbit the hero
using the 16-entry offset table `8790`, hit source 9, `hits` per orb.

## 7. Enemy records and the AI overlay

Object table at `[C010]`, 16-byte records, 0xFFFF-terminated (`struct obj` in
`src/fight.c`):

| Off | Field | Notes |
|---|---|---|
| +0 | u16 map col | high byte 0xFF = inactive (`0xFF00` on removal) |
| +2 | u8 row | ring row of the sprite's top-left (sprites are 2×2 cells, gfmcga `3363`) |
| +3 | u8 ring col | recomputed every frame (`8D38`), 0xFF off-ring |
| +4 | u8 type | bits 0-3 class (drop/EXP/contact tables) or item id; 0x08 dying; 0x10 item; 0x20 sword-immune; 0x40 no contact damage; 0x80 solid |
| +5 | u8 hit | bits 0-4 source; 0x20 hit this frame/stunned; 0x40 pending; 0x80 AI-private |
| +6 | u8 phase | AI animation/state; death counter |
| +7 | u8 flags | bits 0-3 drop id; 0x10 tall (uses the next record too); 0x20 event object; 0x40 clears row of object [+A] on death; 0x80 hero-overlap latch |
| +8 | u8 hp | 0 at spawn; eai1 sets 2 on first update (`A27C`) |
| +9 | u8 next | AI state; after death 0 = vanish, 0x10 = become item |
| +A | u8 link | |
| +B | u16 home col | 0xFFFF never respawns (event objects: flag pointer) |
| +D | u8 home row | (event objects: flag mask) |
| +E | u8 home type | |
| +F | u8 timer | respawn timer: counts up and **sticks at FF**, from then on a spawn attempt every frame (`8D96..8DA2`); pickup counter |

Per-frame enemy pass (`8D19`): for each active object inside the ring, restore
the cell under its marker, expose the hit bit, call the AI (or the built-in
dying/item state machine when `type & 0x18`), then write the marker
`0x80|index` at the new (row, rcol) saving the covered cell in `ED20[index]`.
Respawn (`94FF`) only off-screen: ring col not 0/35, and either row not within
24 rows below `scroll_row−2` or ring col outside 3..31, with no sprite in the
3×3 around the spawn cell. Map scrolling re-marks objects in the uncovered
column (`6776`/`6915`).

**AI overlay (eai1..8.bin, boss *.bin) at BASE:A000, raw:**

| Address | Content |
|---|---|
| `[A000]` | entry. Called per live enemy with **SI = record, DI = ring cell of its old position, `FF4A` = index**, DS=CS=BASE (`8DF7`). In boss maps called once per frame instead of the whole pass (`8D1D`), and once after loading (`7C27`) |
| `[A002]` | boss info block: +3 u16 boss HP (initial bar value, updated by the overlay via video `[200C]`), +5 u16 EXP, +7 u8 camera/hero screen column, +8 u8 knockback-left flag, +9 u16 name-record ptr — a video `[2010]` positioned label `{x4, y, xoff_px, len, chars}` (xoff 2 for MEDA/LEGA/AKMA/MAO1/MAO2), +B u16 **almas** — 71F2 calls 917C, the almas adder, not the 916B gold one — see docs/ENEMIES.md (boss overlays rebuild the whole C010 list per frame from a part buffer) |
| `[A006]` | pointer to 8 pointers (per class) to 4-byte drop-id lists |
| `A008` | u8[8] EXP per class |
| `A010` | u8[16] contact damage per `type & 0xF` |

The AI moves the record with fight.bin's vectors (SI = record, CF=1 blocked):
4-11 step R, RU, U, LU, L, LD, D, RD (`91E5..926C`, each first probes the
cells beside the 2×2 sprite with vector 23 and refuses ring col ≤1 / ≥0x22);
vectors 2/3 dispatch a step by `AL & 7`; 12-19 are the bare probes; 20-22 ring
address/wrap; 24 hazard test under the sprite; 25 `enemy_killed`; 26
`enemy_take_damage` (the AI must call it when it sees `hit & 0x20`, eai1
`A280`); 27 map col → ring col; 28 damage lookup; 29 spawn a projectile
template at BX; 30 clear projectiles; 31 find a visible free object; 32 current
tiles under the sprite. Kernel `[11A]` supplies randomness (`FF1B`).
eai1 dispatches on `type & 0xF` through a table at `A262` (`A254`); enemies
standing on a hazard tile are killed outright (`A26A`).

## 8. Items, doors, transitions

* Pickups are objects with `type & 0x10`; state = `(type & 0x1F) − 0x10`
  → table `8E14`, dumped from the image as
  `8E32 8E8D 8EE9 8EF6 8FAB 8FAB 8FE8 8FF8 9008 901C 909D 8FAB 903C 907F 9090`:
  **0** sword-breakable (`8E32`; its `next` chains to whatever it hides), **1**
  a floor block that gives way (`8E8D`: armed when its row − 3 is `FF35` and its ring
  column is `[83]+3+([C2]&1)*2` or one more -- sound 0x12, nothing else that frame;
  then each frame `type &= 0x7F`, a step down (9255), and on the 4th count of
  `phase += 0x80` it goes, `914C`), **2** flash, **3** treasure box (`8EF6`, prize by `(phase & 0xF) − 1`
  over the **seven**-entry table at `8F33` — `8F41` 50 gold, `8F4D` 100, `8F59` "nothing
  in the box", `8F5F` 500, `8F6B` 1000, `8F77` the **Glory Crest** (`[0x9B] = 0xFF`),
  `8F83` the **Enchantment sword** (`[0x92] = 6` and a reload of the blade's cells);
  digit **0** is not a prize at all — `8F01` falls through to `8F07`, which turns the
  box into whatever its `next` hides.  `8EFC` asks for sound **0x14**; every pickup
  that goes through `90D3` (keys, key items, the Hero's Crest, the message chest) asks
  for **0x11**, and the two potions ask for none),
  **4/5** coins, **6** key, **7** lion key, **8** potion (+80 HP over 10 frames),
  **9** full potion, **A** the cavern's key item (`909D`→`90CA`/`90B8`), **B** a
  **coin** (it jumps to `8FAB`, the same handler as 4/5 — `8FC0` pays 100 **almas** for
  any `type & 0x0F` other than 4/5), **C** the message chest, **D** the **Hero's
  Crest** (`907F`), **E** key item 1.  (An earlier revision of this list had A/B as
  shoes and put the crest at E; the jump table above is the authority.) Touch test `9190`: item top-left within
  rows −1..+2 / cols −1..+2 of the hero's top-left (a 2×2 sprite overlapping the
  3×3 hero).
* Doors: DCHR cell 0x4A one row above the hero's top-left + "up" (`7A83`);
  record in the C00A list (`struct door`), keys via `7E15`; transition
  `7B32..7D61` reloads the map with `KRN_LOAD` mode 1, positions the hero at
  `dest_col−16 / dest_row+1−row_bias` (`7DC1`) and walks him in 26 frames
  (`7C6E`). The message text table for locked doors / items is at `9A1E..`.
  Passing through an **unlocked** door also ORs the door record's mask into its
  flag byte (`7B25`: `mov bx,[si+9] / cmp bx,-1 / mov al,[si+0xB] / or [bx],al`) —
  that is how the post-boss exit door records "cavern cleared" (`[03] |= 0x20` in
  MP10), and the `C00C` patch lists key off exactly those bytes.  Likewise
  removing an **event object** (`+7` bit 5) ORs `+D` into the byte at `+B`
  (`914C`) — MP10/MP20/MP30/MP31 have 30 of them, so without it treasure and
  boss chests respawn and no map patch ever fires.
* The in-game menu overlay lives at arena:C000 and is swapped into A000 to
  run (`72D9`), result `FF4B == 8` warps to town.

## 9. Port milestones

**(a) walk around cavern 1 with correct collision** needs: §2 camera model,
§3 lists from mpp1 cell 0 (passable = list; body-solid 0x40-0x48), §4 body =
middle column, §5 horizontal 1 cell/frame with the 3-step test, rise 2 rows /
fall 1 row per frame with the floor rule (1-cell-gap walkover when moving),
landing crouch, ladders 1-2 rows/frame, elevators, and the 84.5 ms frame.

**(b) kill one enemy with correct damage** needs: the object record, marker
placement, `eai1` initial HP 2, contact damage 5 (class 0/1) per frame with the
2-cell knockback, sword shape table (section 0, frames by `FF46`), hit → stun →
vector 26 → `sword_base[0] + level/2 = 1 + level/2` per hit, death phase 3 →
drop, EXP `A008[class]`.

## 10. Not decoded / uncertain

* **Swing length** — how `FF46`/`attack_var` advances and when `attacking`
  clears (gfmcga `3E45`/`3F1A`) is not decoded; it is the one combat number not
  traceable to an instruction.  `port/combat.c` approximates 6 rendered frames
  (3 shapes × 2).

* Which kernel mode-4 blocks hold sword levels 4-6 (sword.grp has 3 sections).
* `[0x8D]` "level", `[0xE4]` attack bonus, `[0x7F]`, `[0x49]`: roles inferred
  from the formulas only; the town/shop overlays that write them are not yet
  decompiled.
* The renderer side (gfmcga) of the hero animation frames (`E7`, `FF3F-FF41`,
  `FF44-FF46`) and enemy sprite frame selection.
* Magic spells 1-7 individually (only the shared machinery is described),
  the boss AI overlays, the message renderer `740E`, fixture-C variants
  (`8244` table), signs (`78DD`).
