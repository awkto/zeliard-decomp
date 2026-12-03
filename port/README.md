# Zeliard SDL2 port

A from-scratch C11 re-implementation of the Zeliard engines that reads the
original game files directly.  Status: **caverns 1-3 and their bosses are playable
end to end**, and `make playthrough` walks them with nobody at the keyboard —
Garland walks out of Muralla Town through the cavern gate at column 205, fights
his way through MP10, walks back through the MURALLA door, and dying in the
caverns sends him back to the Sage.  **The game boots the way the
real one does**: with no command-line argument it plays the whole opening demo —
the scrolling prologue over the pendant, the storm, the demon's warning, the
ZELIARD title screen, the STAFF credits and the fifteen-picture storm demo with
its typed narration and lip-sync — and then starts a new game in Felishika's
Castle; Space or Return skips an act.  The **ending** (`--ending`) and the
**"a Tear of Esmesanti"** cutscene (which now plays out of every boss room's
exit door) are in as well.  All nine caverns render
and run their own enemy AI; projectiles, magic and the orbiting spheres work;
elevators, moving platforms, locked doors and message boxes work.  **The
cavern-1 boss can be reached and killed**: the Cangrejo fight, its EXP/gold
award and the post-boss transition that opens the exit door all run.  **The
shops work**: the proportional text box, the menu widgets and the eight
overlays' own text and price tables, so swords, shields, potions, healing,
inn nights, banking, spells, levels and the NAME.USR save are all in.  **The
status / inventory screen works** (select.bin: Enter in town or in the caverns —
spell selection, the worn key item, the eight potion effects and the Kioku
Feather warp), and so does the **town dialogue box**.  **The game has sound**:
an OPL2 core written for this port plays the AdLib arrangement of the original
`.msd` scores on the original tick model, the town and every cavern get the
score their level record names, and the `FF75` sound effects run through
`SNDADLIB.DRV`'s own tracks and patches; `--speaker` plays the PC-speaker
arrangement instead and `--tandy` the Tandy / PCjr one (an SN76496 chip model
driven by `MSCJR.DRV`'s and `SNDJR.DRV`'s own register writes).  **Every one of the eleven boss overlays is ported** —
DRGN, AKMA, MAO1 and MAO2 were the last four — and the HUD now draws its own
gauge troughs, the LIFE / PLACE / GOLD / ALMAS labels and the place name, all
pixel-identical to the DOSBox captures.  **The screen is complete**: `mole.bin`'s
stone frame, the strip above the playfield and the grey HUD panel with its
item-slot frames are decoded and painted, `ympd.bin` / `ckpd.bin` paint the
mountain and cave backdrops with their three parallax strips, and `encnt.grp`'s
"ENCOUNTER!" card flashes when a boss room opens — `docs/screenshots/cavern.png`,
`town.png` and `menu.png` now match the port over the **whole 320x200 screen**.
The `.usr` save file **round-trips
through the real game**: a file written by `port/` loads under DOS with F7
"Restore Game", and because *every* town's map records carry a cave entry that
is now enough to reach the second half of the game — cavern 4, 5, 6 and 8, four
more towns and **Paguro**, cavern 7's boss, were captured that way for this
milestone and are diffed in `make verify` (see "Ground truth" below), along with
MP70 and MP81, the last two maps a town door reaches.  Cavern 1's intended route
was worked out at the same time, and **all three of caverns 1-3's boss rooms are
now entered and left through their own doors, twice each**, with nobody at the
keyboard: once for the fight, once for the reward the map hands back afterwards
(see "What 72F1's third poke is for").

```
cd port
make                 # port/zeliard (SDL2 if pkg-config/sdl2-config finds it, else headless) + 17 test binaries
make test            # physics (221) + combat/AI (260) + town (176) + boss (642) + shop (205)
                     #   + status (93) + playthrough (207) + audio (426) + cutscene (52)
                     #   + video (198) + config (367) + sync (144) + mapview (113) + smooth (255)
                     #   + legend (149) + prompt (62) = 3570 assertions.  Needs no game files:
                     #   every binary skips its data half when zeliard/ is not there.
make verify          # 235 headless renders diffed against the DOSBox captures in docs/screenshots/,
                     #   plus the gd decoders vs tools/grp2png.py over all 31 intro/ending resources
make playthrough     # the same two routes as test_playthrough, with the step-by-step log
./zeliard            # the real boot: the opening demo, then Felishika's Castle
./zeliard --no-intro # straight to the castle (needs ../zeliard/ZELRES1-3.SAR or zeliard/ in the cwd)
./zeliard --intro-act 3   # just the storm demo; --ending plays enddemo
./zeliard --town 1   # start in Muralla Town instead
./zeliard --map 1 --sword 4 --level 40 --life 800   # the cavern-1 boss room (mp1d)
./zeliard --town 1 --gold 5000                     # Muralla: the shops are at 39/59/111/138/172
./zeliard --map 0 --potions 0,5,6,7 --spells 1,3,6 # then Enter: the status screen with something in it
./zeliard --map 0 --magic 7=5                 # spell 7 selected with five charges (#88)
./zeliard --speaker                                # PC-speaker music instead of AdLib
./zeliard --tandy                                  # Tandy / PCjr (SN76496) music and effects
./zeliard --headless --frames 1600 --script ".1600" --music 4 --dump-audio mus1.wav
./zeliard --town 2 --town-col 210 --gold 20000 --level 12 --save ZCAV2   # write ZCAV2.usr
./zeliard --load ZCAV2                             # ... and resume exactly there
./zeliard --map 22 --level 20 --life 900           # the Dragon (mp7d); 28 = Alguien, 30 = Jashiin
./zeliard --video cga     # ... or cga2 / ega / hgc / tandy: the game through any of the
                          # five original drivers, at that driver's own screen size
```

SDL2 is optional at build time.  Without the dev package the same binary is built
headless-only: `--screenshot`, `--script` and `--frames` still work, so everything can
be verified on a server.  If SDL2 lives somewhere unusual, put `SDL_CFLAGS`/`SDL_LIBS`
in `port/local.mk` (auto-included, gitignored).  `compat/SDL_config.h` is a generic
config shim for compiling against bare SDL2 headers (`-Icompat -I<sdl2 headers>`).

## Fast-forward (turbo)

Hold **Shift** (either one; `key.turbo`, `pad.turbo`, or the **FF** touch button, which is
held like a key) and the game runs about **6x** faster; let go and it returns to normal.
It is a host feature: the engine runs exactly the same frames in the same order, they just
come round sooner and only one in three is drawn, so nothing in the game state, the traces
or the scenarios can differ.  It is never active headless (`--trace`, `--script`).  A small
yellow "double chevron" in the top right corner of the window shows it is on; like the
save-state confirmations it is drawn by the presentation layer, never into the engine
framebuffer.  **Music and effects play fast** instead
(#130): the audio clock that steps the drivers (INT 8, 236.7 Hz) runs `TURBO_MULT` times faster
while the synthesiser's sample rate is untouched, so tempo goes up like a fast-forwarded tape and
pitch stays put; effects are ticked by the same clock and so keep step with the 6x frames.  The
flag is an `SDL_atomic_t` (`audio_set_turbo`), read once per audio callback chunk, so release
returns to 1x with no gap, pop or desync (the sample stream is continuous).  It works
in caverns, towns and cutscenes; it is off while the game is paused.  The constants are
`TURBO_MULT` and `TURBO_SHOW` at the top of `main.c`.

**Every clock starts again when the hold begins or ends** (#141, #156): nothing that ran at 6x is
owed afterwards at 1x.  The game's frames (`frame_clock_base`) and the cutscenes' keep no debt
through a hold; a shop or sage's own clock (`shop_pace`, the 236.7 Hz ticks of its text and
animations) is taken at the rate of the moment, the `--fast-talk` phase's times fast-forward's,
and a change of either starts it from now.  It used to change only with the phase: after a hold
in a shop the ticks run at 6x were owed again at the normal tick, and 5 s of fast-forward in
Felishika's opening talk stalled the next step by 7-9 s (the clock 20 s ahead), every key pressed
meanwhile landing at once -- the "queued" presses of #156.  `port/tools/ff_latency.sh` measures it
on a real windowed run under Xvfb: `ZEL_LAT_LOG=FILE` (test only) logs each key edge, engine step,
present (and how long it blocked), shop picture and fast-forward change with its time, and
`port/tools/ff_latency.py FILE` prints key -> step and key -> picture latency for taps before and
after a hold and the step cadence second by second after the release.  After the fix the talk's
steps come every 84 ms from the release on (key -> step under 90 ms); a cavern and a town street
measure the same before and after a hold, with and without the fix (67.6 / 101.4 ms steps at
speed 4 / 6, key -> picture under 100 ms, presents blocking no longer than before the hold).

## Web build (Emscripten, issue #59 step 1)

`packaging/web/build.sh` builds the port with Emscripten (`emmake make zeliard.js`)
into `build/web/{index.html,zeliard.js,zeliard.wasm}`.  CI does it in the
`emscripten/emsdk` container (pinned 3.1.64): `.github/workflows/web.yml`, on pushes
to `ci/web*` and on manual dispatch, uploads the folder as the `zeliard-web`
artifact.  It is code only; no game data is built in.

* **Loops.** This is step 1: `-sASYNCIFY`, no loop inversion.  `frame_wait` and the
  cutscene frame pacing call `emscripten_sleep(0)` once per frame under
  `#ifdef __EMSCRIPTEN__`, so the existing blocking loops hand control back to the
  browser.  Native builds and traces are unchanged.  Step 2 (a per-frame step
  function) would remove ASYNCIFY's size and speed cost.
* **Game files.** `index.html` asks for the game folder (`<input webkitdirectory>`)
  or a zip of it, writes the files into MEMFS `/game` (rooted at the folder that
  holds `ZELRES1.SAR`) and calls `main` with `--dir /game --touch auto`.  Starting
  happens inside the file-input event, which is the user gesture SDL audio needs.
  Nothing leaves the browser.
* **Persistence.** IDBFS is mounted at `/libsdl` (what `SDL_GetPrefPath` returns), so
  `zeliard.ini` and the save states persist.  `.usr` saves go next to the game
  files, so the page mirrors changed `.usr` files into `/libsdl/usr` and puts them
  back into `/game` on the next visit; `FS.syncfs` runs every 3 s.
* **Browser keys.** `packaging/web/keys.js` (a self-contained script `index.html` includes)
  claims the game's keys while it runs: it calls `preventDefault()` on F1..F12 (not F5),
  Alt, Ctrl/Alt+1..9, Ctrl+. , Ctrl+\\, Backspace, Tab, Space and the arrows, so the page
  and SDL keep them (SDL still sees every event).  It cannot claim a few reserved
  combinations in a normal tab, and it asks for the Keyboard Lock API once the game is
  fullscreen (F or F11, Chromium only), which releases those too.  What a browser does with
  each key outside fullscreen:

  | key | game use | browser | outcome |
  |---|---|---|---|
  | Ctrl+1..9 | save slot | Chrome/Edge/Firefox: switch to tab N | Chrome and Edge reserve it on some platforms and do not let a page cancel it; Firefox lets `preventDefault` through.  **Use Ctrl+Keypad 1..9**, or fullscreen (keyboard lock), or the F7 menu |
  | Alt+1..9 | load slot | Linux Chrome/Firefox: tab N; Windows Firefox: tab N | cancelled by `keys.js` where the browser allows it; **use Alt+Keypad 1..9** otherwise |
  | Ctrl+. and Ctrl+\\ | quick save / load (slot 1) | nothing | work everywhere |
  | F1 | music toggle | help (Chrome/Firefox) | cancelled by `keys.js` |
  | F3 | video filter | find next | cancelled by `keys.js` |
  | F7 | Restore Game menu | caret browsing prompt (Firefox/Chrome) | cancelled by `keys.js` |
  | F9, F2 | speed menu, sfx toggle | nothing | work everywhere |
  | F, F11 | fullscreen | F: nothing; F11: browser fullscreen | F11 is cancelled, SDL's fullscreen runs instead (and unlocks the keyboard-lock keys above).  Either key works: SDL's Emscripten port defers the request to the next input event handler, which still counts as the user's gesture |
  | F12 | screenshot | developer tools | cancelled in the page; the shortcut Ctrl+Shift+I still opens them |
  | Shift | turbo | nothing | works everywhere |
  | Alt (magic) | magic | menu bar on Windows/Firefox on release | cancelled by `keys.js` |
  | Ctrl+W, Ctrl+T, Ctrl+N | none | close tab / new tab / new window | the browser never lets a page cancel these outside fullscreen (the game does not use them; Ctrl is also the cavern sword key, so a stray Ctrl+W can close the tab: go fullscreen with F11 first) |

  Headless Chrome has no browser shortcuts, so the repo's browser test can show that the
  page cancels the keys (`defaultPrevented`) and that the game acts on them, not that a
  real browser's reserved keys are released; the table is from the browsers' documented
  behaviour, so check Ctrl+1..9 in the browser you play in.  The touch overlay's SAVE
  and LOAD buttons (quick slot) are the always-available alternative on a phone.
* **Start-screen settings.** `index.html` shows Display / Gameplay / Audio / Controls settings and the
  full shortcut list before Play, and a `?` key or button opens the list in game.  `zeliard.ini` is the
  single source of truth for filter, video, aspect, zoom, smooth, wide, fullscreen, music and sfx: the page reads
  it after syncfs and edits only those keys.  The web build writes the ini when V/Z/T/W/F/F1/F2 change
  something (`prefs_save`), since a tab never exits.  Game speed (`--speed`; the page's default is
  the digit 6, #145) and touch mode (`--touch`) live in localStorage, passed as flags, so the page
  always names the speed and the ini's `speed=` does not apply there.
* **Network.** `net_fetch.c` is the `net.h` backend (an `EM_ASYNC_JS` `fetch()`, at most 8 s a
  request; `emscripten_fetch`'s synchronous mode needs pthreads, which this build lacks), so
  `--sync` can work from a page whose host serves the sync API, with `sync`, `sync_base` and
  `sync_key` set in `zeliard.ini`.  The page offers no sync UI and sets none of them, so by
  default nothing is synced.  A queued push runs in `frame_wait` after a frame is presented.
* **Touch.** The #54 overlay uses SDL finger events, which SDL2's Emscripten backend
  generates from the canvas's touch events.

## Installing on Linux

Each release (a `v*` tag) carries two Linux packages, built by
`.github/workflows/linux-release.yml` in a `debian:12` container so they run on
anything with glibc 2.36 or newer:

- `zeliard-decomp_<ver>_amd64.deb` — `sudo apt install ./zeliard-decomp_<ver>_amd64.deb`
  (depends on `libsdl2-2.0-0` and `libcurl4`; installs `/usr/bin/zeliard-decomp`, a desktop
  entry "Zeliard (decomp)" and icon).  The package, command and desktop entry are all named
  `zeliard-decomp` so it installs side by side with the emulated build's `zeliard` package.
- `zeliard-decomp-<ver>-x86_64.AppImage` — `chmod +x` and run; SDL2 is bundled, so
  nothing else needs installing (it still uses the system's X11/Wayland/audio).

**The game files are not included** (they are copyrighted).  Give the port your
own copy of the folder holding `ZELRES1-3.SAR`, `GAME.BIN`, ... in any one of
these ways; the first that has all three `ZELRES*.SAR` wins:

1. `zeliard-decomp --dir /path/to/the/files` (`zeliard` when built from source; the folder is then remembered);
2. the folder remembered in `zeliard.ini`;
3. `~/.local/share/awkto/zeliard/game/` — copy the files here and launching from
   the desktop menu just works (this is `SDL_GetPrefPath("awkto","zeliard")` + `game`);
4. `zeliard/`, `../zeliard/` or `./` relative to the working directory.

With none of them, the port says so (message box and stderr) and lists these
places.  Nothing is ever written next to the binary: settings
(`zeliard.ini`) and saves live under `~/.local/share/awkto/zeliard/`.

To build the packages locally (needs docker and curl; nothing else):

    packaging/linux/build.sh            # version from `git describe`
    packaging/linux/build.sh 1.2.3      # or explicit
    # -> build/zeliard-decomp_<ver>_amd64.deb  build/zeliard-decomp-<ver>-x86_64.AppImage

The version of a release is its tag without the `v`.  The icon is original
artwork drawn by `packaging/linux/make-icon.py` (a sword; it uses no game data).
To cut a release: `git tag v1.2.3 && git push origin v1.2.3`.

## Building for Windows

Releases (`v*` tags) carry `zeliard-<ver>-windows-x64.zip` next to the Linux
packages: `zeliard.exe`, `SDL2.dll`, `README.txt`, `LICENSE`.  No game files are
included; point it at your own copy with `zeliard.exe --dir C:\path\to\game`
(file-name case does not matter, see `game_fopen` in `sar.c`).

It is a mingw-w64 cross build from Linux, no Windows machine or MSYS2 needed:

    sudo apt install gcc-mingw-w64-x86-64 make zip unzip curl
    packaging/windows/build.sh [version]      # -> build/win/zeliard-<ver>-windows-x64.zip

The script downloads the pinned SDL2 mingw dev release (2.30.9, sha256-checked),
builds in a scratch copy of `port/`, checks with `objdump -p` that only Windows
system DLLs plus `SDL2.dll` are imported, and zips.  CI is
`.github/workflows/windows-release.yml`: it runs on `v*` tags (uploading into the
same GitHub release as the Linux job, whichever finishes first creates it), on
pushes to `ci/windows*` branches and on manual dispatch (the last two leave the
zip as a workflow artifact only).

Not in the Windows build: save sync.  libcurl is not bundled (its DLL closure is
large and unpinned), so `net_stub.c` is linked and `--sync` reports "built without
network support"; a WinHTTP backend behind `net.h` is the clean follow-up.  The
exe is a console-subsystem program so messages show in the terminal.  Checked
under Wine: the exe's `--screenshot` output is byte-identical to the Linux
build's.

## Controls

### Cutscenes (opdemo / enddemo)

| key | action |
|---|---|
| Space / Return | abort the current act (`[FF1D]` / `[FF29]`); the next one starts |
| any pad button, a tap | the same, under Modern UI or Modern controls (#154): the touch overlay has no Enter pill any more |
| Esc | skip the rest of the cutscene |

### Caverns (fight.bin)

| key | action |
|---|---|
| Left / Right | walk 1 cell (8 px) per frame; the world scrolls, Garland stays on screen column 12 |
| Up | jump (hold for up to 2 rows), climb a ladder, enter a door, **ride an elevator up**; with Left/Right: diagonal jump.  **Z is no longer a jump key** (it is now the zoom toggle, below); the arrows are the only default movement keys |
| Down | crouch, descend a ladder, let go of a ladder, **ride an elevator down** |
| Space (or X / Ctrl) | **attack** — sword slash; with Up an upward slash; held with Down while airborne a down-thrust (×2 damage) |
| A (hold) | **combo** (`key.combo`): Up+Down held and the sword pulsed automatically, so you attack while steering; Left/Right still walk |
| S (hold) | **auto-fire** (`key.autofire`): repeated fresh sword presses while held; **Down + S** holds the sword steady instead (the downward piercing thrust) |
| Alt (or C) | **cast the selected spell** (`magic_sel`, picked on the status screen) |
| Enter | **the status / inventory screen** (select.bin): pick a spell, wear a key item, drink a potion |
| F1 / F2 | toggle the music / the sound effects (STICK's own hotkeys) |
| F3, V | **cycle the display filter** (`key.filter`): integer → sharp-bilinear → smooth → scanlines → soft-scanlines → crt → crt-curved; the name flashes on screen (presentation only; remembered in the config) |
| F7 or \\ | **Restore Game** (the original's own hotkey, #42; plain `\`, Ctrl+`\` stays quick-load): *Sure?(Y/N)*, then the *Input name:* box with the `*.usr` list; see below |
| F9 or Backspace | **Speed change** (the original's own hotkey, #116): *Select 0-9:*; see below |
| touch | on-screen controls (`--touch auto\|on\|off`, see `touch.c`): joystick, Sword, Magic, Combo, 1-9/Y/N, Esc, Items, quick save/load; under Modern UI or Modern controls the modern look (#154): stick, the A / X / Y / B diamond (JUMP, ATTACK, SWIPE, MAGIC), ⚙, START, MAP, ZOOM, FF |
| M | **map viewer** (`key.map`): in a cavern the whole current map, painted live from the game's own tile bank (`mapview.c`), with a blinking red hero marker and door markers (yellow, orange-red when locked, cyan into a town), each labelled from the door records: the town and which end (`TUMBA E`), `BOSS DRAGON`, or a pair number shared by both ends (`3 RIZA`; a letter when both ends are in the same map).  Annotated from the game's own data (#128): air currents and belts as green/orange arrows (the tile bank's classification lists), the travel range of every lift, gate and patrolling platform, and the chests (with their prize), Keys, potions, key items, breakable rocks and drop-away floors, dimmed once taken (the event flag the game itself sets).  The footer legend wraps onto two lines and drops its tail in a narrow window; the game is held while it is up.  The map wraps, so when it does not fit the window at 4 px per cell the arrows (or the movement keys) pan it with wrap-around, Home re-centres on you; `+` / `-` or the mouse wheel zoom (round the pointer) and a left-button drag pans (#142); M or Esc closes.  On a phone (opened with the touch controls up) it opens zoomed to fill the screen with every row, takes the fingers -- drag to pan, pinch to zoom, double-tap to re-centre -- and closes with its X or Back.  In a town it flashes *No map in town*.  Drawn in the presentation layer only, like the save-state messages: the engine framebuffer, traces and `make verify` never see it. |
| F12 | dump the framebuffer to the `--screenshot` file |
| F / F11 / Alt+Enter | toggle fullscreen (`key.fullscreen`; the window is resizable; `--fullscreen` starts there) |
| Z | **zoom** (`key.zoom`): crops the decorative stone frame so the playfield and the HUD panel under it fill the window (`--zoom` starts there; remembered as `zoom=` in the config).  Applies to the cavern, the town, the shops and the status screen, which share one frame; the title, the intro and the ending are full pictures and are never cropped.  Flashes *ZOOM ON* / *ZOOM OFF*.  Presentation only (a source rectangle in `present.c`), so it combines with every display filter including crt-curved.  **In the wide view (W) Z is a four-level zoom** (#126, `docs/WIDESCREEN.md` 8.1): *cropped* (the above), *normal* (the 36 x 18 view), *zoom-out 1* (36 x 24 cells, 384x248: 6 more live rows) and *zoom-out 2* (62 x 28 cells, 592x280, about 16:9: 10 more rows and 13 more columns each side, all live with the wide simulation below; a cavern that runs a narrower ring shows the columns past it as scenery, drawn from the map and shaded a quarter).  The level only changes how much of the live ring is shown, never the simulation.  The level is `zoom=0..3` in the config (0 normal / off, 1 cropped, 2 and 3 the zoom-out levels; `--zoom` is 1, `--zoom=N` any), the flash names it (*ZOOM: OUT 2*), and the web start screen has a Zoom select.  It works with T (the extra rows and the scenery slide too), every filter, fullscreen and the M viewer; a boss room, town or menu keeps the original frame.  Outside the wide view Z stays the plain crop on / off |
| T | **smooth scrolling** (`key.smooth`, `--smooth` / `--smooth=N`, `smooth=0..4` in the config; off by default; #127, #138, #161): T cycles five modes, the name flashing on screen (`SMOOTH: OFF / CAMERA / FULL / SOFT / HYBRID`).  **Camera** (1; the old `smooth=1`, `on` and plain `--smooth`) is the slide described below, unchanged: every move, the camera's and each sprite's, slides over the one step it happened in.  **Full** (2) keeps that camera and spreads each enemy's, shot's, spell's and town NPC's *own* move over that object's own pace (the steps since its previous move, up to 4): a slime that steps a cell every 4th step glides at 2 px a step instead of sliding 8 px in one step and standing for three, which is what made camera mode feel uncanny (the world glides, the enemies hop).  A move that comes before the glide is done starts from where the object is shown, so nothing snaps back; a spawn, a slot that became another object, a jump of more than 3 cells, a door or a camera jump snaps.  Objects are matched on the low five bits of their type, so the AIs' state bits (0x60, 0x80) do not break a glide.  The hero and the lifts, gates and platforms keep the per-step slide, so a lift stays locked under him.  The cost: a gliding object is shown up to (pace - 1) / pace of a cell behind where the game has it (never ahead); collisions are the game's, unchanged.  **Soft** (3) is camera's slide on an ease-out that lands at 60 % of the step and holds (at speed 6's 4 frames a step: 8, 3, 0, 0 px to go): the world and the sprites land on the original's cells together every step, so the original's step rhythm stays but nothing jumps 8 px between two pictures.  (A 2 or 4 px quantised glide was the other candidate; at 4 display frames a step a 2 px quantum is the linear slide itself and 4 px is a half-cell judder, so the ease was chosen.)  **Hybrid** (4, #161) is camera's linear slide for the world, the hero, the lifts and the town's backdrop strips (a held key scrolls at a constant speed: 1 source pixel a refresh at speed 6 on a 120 Hz display with the step locked, below), while each enemy, shot, spell and town NPC makes its *own* cell move (its offset less the world's) on Soft's ease-out: enemies hop on the game's beat while riding a steady world, instead of camera's "world glides, enemies jump 8 px" or Full's "enemies skate, up to 3/4 of a cell behind".  The hero follows the camera, so he stays locked to the scroll.  `ZEL_LIVE_SCRIPT=TOKENS` (test only) feeds `--script` tokens to a windowed run, and `--smooth-log` adds `SM O` lines (each enemy's drawn position per picture), for recording and measuring the modes.  The camera slide: the game still steps about 12 times a second in whole 8 px cells and the new state is on screen the moment it happens, but the cavern's scroll, the hero, enemies, shots and spells are drawn displaced back to where the previous step had them and slide to their true place over the step (`smooth.c`; the offset at progress `t` is `(previous - current) * (1 - t)`, linear, so a held key scrolls at constant speed).  The moving fixtures (A elevators, B gates, C platforms, which the game keeps as ring tiles) get their own slide by screen-cell delta, drawn over the scenery, so a lift the hero rides stays under him while the rock scrolls past (it used to slide with the world and wobble against him).  The HUD and frame never move.  It is pixel-quantised in the 320x200 source, so it works through every filter and zoom, and it switches itself off during fast-forward (Shift), menus and cutscenes.  In the native builds the display's own frame clock paces it too (#161, `fclock.c`; see *Lock step to display* below), so it presents once per refresh at the display's real rate (120 Hz on a 120 Hz phone, not the 60 Hz the timer used to assume).  In the web build the display frames (`requestAnimationFrame`) are the clock (#131): a step is begun by the first frame at or past its deadline (the game's schedule and average rate are untouched), so it lasts a whole number of frames known in advance (4, one in about 18 lasts 5, at speed 6), the slide is spread over exactly that many frames, one picture is drawn per frame inside that frame's callback, and the last picture of a step is the one before the next step's first, so there is no short slide, doubled picture or timer-driven present.  The camera's own 2 and 3 cell moves (it re-centres on a turn, a fall, a landing) slide too; only a move of more than 3 cells (a door, a teleport) is left alone.  `--smooth-log` (test only) prints one `SM` line per present and per step to stderr, for measuring it (`packaging/web` pages take it through `callMain`).  In a town the same slide covers the map tiles (8 px a scroll step), each of the three parallax backdrop strips by its own step (4, 8 and 16 px, taken from the change in `back_steps`, so they keep their true relative rates and never tear against each other or the map), the hero (his own screen-column delta) and each NPC (its screen-cell delta, matched by record index); a door, a shop entry or a new town has no history and is not slid, and shops, the status screen and dissolves are drawn plain.  `ZEL_PRESENT_DUMP=dir` writes every presented picture as a PNG, for recording what it does.  Presentation only: `make verify`, the traces and the scenarios never reach it. |
| L | **legend** (`key.legend`, #149): the compendium of items, weapons, spells, towns, bosses and enemies, built from the game's own tables; see [The legend](#the-legend-l-149).  L again or Esc closes it. |
| W | **wide cavern view** (`key.wide`, `--wide`, `wide=` in the config, a checkbox in the web start screen's Display settings; off by default; #126, `docs/WIDESCREEN.md`): a 384x200 picture, a 16:10 shape (36 columns instead of 28), and Z's zoom-out levels up to 62 x 28 cells.  **It changes the game** (#126 step 5, `docs/WIDESCREEN.md` 8.4): the caverns run a wider ring, 70 columns (`E` = 17 more each side; a map too narrow for that takes the most it can: MP84 11, MP62 16), so everything in the zoom-out 2 picture is simulated (enemies walk, turn and shoot there, lifts move, water and lava animate, shots fly) and the ring's 4 hidden columns each side, where respawns and the ring-edge rules happen, stay off screen as in the original.  Aggro ranges are the original's.  W takes effect for the simulation at once: at the end of the frame the cavern is re-laid out for the other ring, the hero on the same cell and everything else as it was (enemies, shots, lifts; `docs/WIDESCREEN.md` 8.5), and so is a state load whose state ran the other ring (a state saved with W off, or before the wide view existed).  While paused the view shows the ring it has, the columns past it shaded, until the game steps again.  The stone frame keeps its 48 px sides, the strip above is tiled and the HUD panel stays its size, centred.  Z crops to the playfield and HUD and, in this view, goes on to the zoom-out levels (the Z row), T slides the wide picture, and every filter (crt-curved included) and the M map viewer work on it.  Boss rooms, the walk-in, the encounter card, the death dissolve, the status screen, towns, shops and cutscenes keep the original 320x200 frame (the window letterboxes it); MCGA only.  It is never on under `--trace`, `--headless` or `--screenshot` (`--wide --trace` is an error), so `make verify`, the traces and the scenarios run the original ring and are byte-identical; with W off the game is the original. |
| *(menu)* | **split step** (Display → Split step in the in-game menu, also the ⚙ menu on Android: Off / Sprites / Wipe; `--split-step[=0|1|2|sprites|wipe]`, `split_step=0/1/2` in the config, the old `on` / `off` still read; **Sprites by default** in the native desktop and Android builds since #145, off with `--no-split-step`, `--split-step=0` or `split_step=0`; #143, #161): each cavern and town step goes out as two pictures one display refresh apart.  **Sprites** (1, #143): the first is the new step's scenery (the scrolled tiles, the fixtures and the HUD) with the previous picture's sprites left where they were; the second, a refresh later, is the whole step with the hero, enemies, shots and spells at their new places.  **Wipe** (2, #161) imitates what the DOSBox builds really show in 120 Hz recordings of both: their screen samples the emulated VGA memory while the original is still drawing a step, top to bottom, so the *bottom* of the playfield shows the new step first and the top follows a refresh later, at a different height every step.  The wipe's first picture is the previous picture with the new step's picture in a band at the bottom of the playfield; the band is 25-75 % of the playfield high, pseudo-random but fixed by the step's number (`smooth_wipe_rows`), so a run is reproducible; the HUD and the rows above the band change with the second picture.  It needs only the previous and the new picture (no scenery pass), applies to the cavern (the wide view and its zoom-outs too) and the town, and `--smooth-log` prints the band of each (`SM W`).  The step clock is untouched (the second picture goes out inside the step's wait), so the game's speed is the same.  Both switch themselves off during fast-forward, while smooth scrolling slides a step, in shops, menus, cutscenes and dissolves, and when a step is too short for two refreshes; with the blade out only the swing's first picture is split (its half-way picture changes only sprites).  Native builds only (the web build has no per-refresh present).  Presentation only: `make verify`, the traces and the scenarios never reach it. |
| *(menu)* | **lock step to display** (Display → Lock step to display; `--smooth-lock` / `--no-smooth-lock`, `smooth_lock=0/1` in the config; **off by default**; native builds; #161): every step lasts exactly `round(step / refresh)` display refreshes (`smooth_lock_frames`), counted on the display's frame clock, instead of the timer's 67.6 ms.  At speed 6 on a 120 Hz display that is 8 refreshes (66.7 ms), so the game runs at 15.0 steps a second instead of 14.8, **1.4 % fast** (speed 5: 10 refreshes, speed 7: 6, also within 1.4 %; on 60 Hz 4 and 5); the menu row shows the rate it runs at, locked and not (`On, 15.0/s (+1.4%)` / `Off (14.8/s)`).  The step sequence the engine sees is unchanged; only its wall-clock pace moves.  It removes the 9-refresh steps a free-running timer beats into (one in about nine at speed 6), with smooth scrolling on or off; with it on, a 1-cell scroll slides over exactly 8 refreshes, one source pixel a refresh.  **The frame clock** (`fclock.c`): on Android the NDK's `AChoreographer` (API 24+, looked up at run time with `dlopen` / `dlsym` since the app's minSdk is 21; its frame callbacks run on a thread of their own with an `ALooper` and hand the vsync time to the main loop; `postFrameCallback64` where the system has it, else the 32-bit `long` time is widened); on the desktop the vsync'd present (a present that blocks ends at a refresh, and the next frame begins when it returns); without either (no choreographer callback within half a second, an Android older than 7.0, vsync off) a timer grid at the display's refresh period.  While smooth scrolling or the lock is on, the main loop waits for the clock instead of sleeping: a step begins in the first refresh at or past its deadline (or, locked, exactly N refreshes after the last one), and every refresh gets exactly one picture: the step's, a slide's, the split's second part, or the held one (the touch controls and the OSD redrawn).  This also drops the old rule that held a present back within a refresh of a deadline, which made 65 % of step pictures on the phone follow a 2-refresh gap: on the clock the step's picture goes out in the refresh after the last held one.  Fast-forward, menus and headless runs never use it.  Test hooks: `ZEL_DISPLAY_HZ=N` makes the clock a timer grid at N Hz (with `SDL_RENDER_VSYNC=0`, a desktop or Xvfb run stands in for a 120 Hz phone), and `--smooth-log` adds an `SM V` line per picture (its kind: `F` a step's, `I` a slide's, `H` held, `1` / `2` the split's parts; the frame number and time; the world and hero offsets), `SM L` per locked step (its frames), `SM M` for refreshes the loop missed and `SM W` for the wipe's band; `ZEL_LAT_LOG`'s `P` lines carry the frame number (`f=`).  Presentation only: `make verify`, the traces and the scenarios never reach it (byte-identical with every option forced on). |
| Esc | **the in-game menu** (#139, see [The in-game menu](#the-in-game-menu-esc)): pauses the game; Esc again or Enter on *Resume* resumes (Esc closes it from any page and the next Esc reopens there, #163), **Q** quits.  The web page keeps the plain pause (window title / its own HTML settings panel) |

**A / S attack shortcuts** (`autoatk.c`, interactive play only).  The game reads the sword as an
*edge* (`set_buttons` latches a 0 to 1 transition, fight.bin consumes it at 6E81), so a held sword
is one swing; the shortcuts therefore pulse it: high one game frame, low the next
(`AUTOATK_PERIOD` = 2 frames).  That is already the fastest the game swings: measured against the
original (`tests/scenarios/pulse_sword|up|combo.zs`: 1 on / 1, 2, 3 off), a slash is 3 frames and an
upward slash (the combo's, Up held) 2, the swing ends inside the frame after, a press during a swing is
latched (`FF1D` stays until `6EF7`) and never cuts it short, and the next swing starts on the next
frame.  So S gives a slash every 4 frames and A an upward slash every 3, about 2.9 and 3.9 swings a
second at the default speed 5 (84 ms a frame), complete swings back to back; a slower pulse gives the
same pattern.  The emulated build's 10 presses/s is wall time and gets the same swings from the same code.
The touch overlay's Combo
button runs the same state machine.  Headless, `--trace` and `--script` runs never use it (their
inputs are the script tokens), so traces and `make verify` are unaffected.

**F7 Restore Game** (#42 step 2b) is the original's flow, from the disassembly: the kernel's
`[11E]` (STICK 092D) polls F7 in town.bin's frame (68DC) and wait loops (704E) and in
fight.bin's frame (716E), and puts up *Restore Game / Sure?(Y/N)*; **N** (or Esc) takes it down.
**Y** runs town.bin 7592: the *Input name:* window (7695) with an 8-slot name box and the
`*.usr` files in the game folder, *Re-Start* first.  Up/Down move the list, **Space** copies the
highlighted name into the box, letters / Backspace / Left / Right edit it, **Enter** accepts (an
empty box becomes *Re-Start* first).  *Re-Start* reloads STDPLY.BIN, any other name NAME.USR; a
missing file shows *User File / Not Found* (Space, then the box again).  Then the page's town is
entered at the saved column, from the cavern too: the same path as `--load`.  Esc in the name box
backs out (a port courtesy, the original has no way out).  `restore.c` owns the dialog; it is
modal over the frozen frame and presentation only.  Differences: not honoured inside a shop, the
status screen or an NPC dialogue box (their wait loops are not re-entered), and not under
`--trace`; the dialog ignores key remapping, and the controller unless Modern UI is on (below:
*Modern UI and the prompts*).

**F9 Speed change** (#116) is the kernel's `[114]` (STICK 07B6), polled in the same per-frame chain
as the pause and F7 services (fight.bin 715F, town.bin 68CD, select.bin AA5D).  It draws the same
box as F7 with *Speed change / Select 0-9:* (0845), waits for F9 to be released and reads a digit
(`read_digit` 085E: anything but a digit is ignored).  The digit is drawn next to the prompt, `FF33`
becomes 10 minus the digit (**9 is the fastest**, `FF33` = 1; **0 the slowest**, `FF33` = 10; the
loader's default is 5, the key `5`), the effect `FF75` = 1 plays, and the box stays up until any
key, direction or fire press restores the screen.  A frame is 4 x `FF33` ticks of the 236.7 Hz
timer (16.9 ms x `FF33`), and the real-time loop follows `FF33` live, so the new speed applies to
the very next frame; `--speed N` is only the starting value (1..10).  The original does not save
the choice (every start is back at 5); the port's windowed builds do (#145): `speed=N` in
`zeliard.ini` holds `FF33` as `--speed` does (`speed=4` is the digit 6), written at exit whatever
changed it (F9, the menu's Speed row, the touch strip's − / +).  With no `speed=` and no `--speed` a
window starts at **`FF33` 4, the digit 6** (67.6 ms a step), the player default
(`SPEED_PLAYER_DEFAULT`, speed.h), which the menu marks *(default)*.  The engine's own default stays
the loader's 5 (`SPEED_DEFAULT`): every headless run (`--trace`, `--script`, `--screenshot`, the
scenarios, `make verify`) starts there, and the shops' pacing (#133) is 84.5 ms at any speed.  A save
state or a `.usr` file carries no speed, so neither changes it.  Esc in the digit prompt backs out unchanged (a port courtesy: `read_digit` has no
way out).  Same restrictions as F7 (not inside a shop, the status screen or a dialogue box; not
under `--trace`); the key is remappable (`key.speed`), the dialog's digits are the number keys
and the keypad.  `speed.c` owns the dialog; headless, the `--script` token `S` presses F9 and the
tokens after it are the dialog's keys (`'7` = a digit, any other token = "any key"), a port-only
token like `F` (docs/HARNESS.md §2); `test_playthrough` covers the dialog.  The kernel's box
spins on `FF18`/`FF29` with no poll site, so no oracle scenario can reach it.

**Modern UI and the prompts** (#152 step 2).  Under Modern UI (below, the touch controls) the four
prompts that read typed keys also answer the stick and two buttons, so normal play never needs a
keyboard.  **OK** is the sword: pad **A** or the sword binding (X), touch **SWORD**, Enter.  **BACK**
is the magic: pad **B** or the magic binding (Y), touch **MAGIC**, Esc.  A line over the bottom of
the picture says which control does what, for the device used last: *A: YES   B: NO* with a pad,
*SWORD: YES   MAGIC: NO* by touch, *ENTER: YES   ESC: NO* on a keyboard.  The touch SWORD / MAGIC
read YES / NO, OK / BACK or PICK / BACK to match.  Pad Start still opens the menu.
- F7 *Sure?(Y/N)*: OK is **Y**, BACK is **N**.  The strip's two big Y and N keys stay, and Y / N
  on a keyboard still work.
- F7 *Input name:* becomes a slot picker.  It opens on the running game's own file, so OK reloads
  that file and not *Re-Start*.  Up / Down (d-pad, stick, arrows) move the list and copy the
  highlighted name into the box, which is the original's Up / Down then Space.  OK loads that name
  (Enter), and BACK closes the dialog (the port's Esc).  A tap on a row selects it and a second tap
  loads it, as before.  *User File / Not Found* takes either button.  No typing is needed, so the
  strip is empty, but a keyboard can still type a name.
- F9 *Select 0-9:*: Up / Down (or Right / Left) change a digit shown in the box with a caret
  under it.  It starts at the current speed.  OK types that digit, and BACK closes the box.  The
  digits 1-9 stay on the strip, and the menu's Speed row and the strip's − / + remain the easier
  way.
- The sage's *Input name:* (kenjpro A559) has the engine's own file list.  Up / Down choose and
  SWORD (pad X, Space) copies the name, as in the original.  Pad **A** (or Back, or the touch ENTER
  pill, which reads OK) is Enter and saves.  Pad **B** (or Y, or touch MAGIC) backs out.  If the box
  opens empty (a game never saved under a name), the next free name of **HERO1**..**HERO9** is
  typed into it.  The strip's wide **NEW** key and pad **LB** type that name at any time, replacing
  what is in the box.
All of this is a host-side translation into the key codes the dialogs (`restore.c`, `speed.c`)
already take.  The sage's name goes in as the characters a keyboard would type (eight Backspaces,
then the letters, into `FF29` = `Town.last_ascii`, one a poll), so the flow, the timing and the
`NAME.USR` written are the original's.  `prompt.c` holds the logic (pure C, `test_prompt`).
Headless runs, `--script` and `--trace` never reach it: every tests/scenarios trace is
byte-identical with `--modern-ui` and without.  Modern UI off changes nothing, and the pad does
nothing in the F7 / F9 boxes then.  The shops' own Yes / No questions were already lists (stick
and sword), and the sync dialog's Up / Down / Enter also take the pad's d-pad, stick, A and B
under Modern UI.

### Town (town.bin)

| key | action |
|---|---|
| Left / Right | walk one column per frame; the map scrolls while the hero is on screen columns 0x0B..0x10 |
| Up | in front of a door: enter it (a shop is logged, a cavern gate hands over to fight.bin) |
| Space (or X) | talk to an NPC 1-3 columns ahead: the **dialogue box** opens; Space turns the page, Alt cancels |
| Enter | **the status / inventory screen** (select.bin); the potion row is disabled in town, as in the original |
| F1 / F2 | toggle the music / the sound effects |
| F3, V | cycle the display filter (integer → sharp-bilinear → smooth → scanlines → soft-scanlines → crt → crt-curved) |
| F7 or \\ | **Restore Game**, as in the cavern |
| F9 or Backspace | **Speed change**, as in the cavern (A / S do nothing in a town: Up is a door there) |
| F / F11 / Alt+Enter | toggle fullscreen |
| Z | zoom: crop the decorative frame (as in the cavern) |
| Esc | **the in-game menu** (#139, see [The in-game menu](#the-in-game-menu-esc)): pauses the game; Esc again or Enter on *Resume* resumes (Esc closes it from any page and the next Esc reopens there, #163), **Q** quits.  The web page keeps the plain pause (window title / its own HTML settings panel) |

### A game controller

Picked up automatically if one is plugged in, hotplug included; the keyboard
keeps working alongside it.  If the controller subsystem will not start, nothing
changes.

| button | action |
|---|---|
| D-pad / left stick | move (past half deflection on the stick) |
| A | jump (the same input as Up) |
| X | sword |
| Y | magic |
| Start | **the in-game menu** (pause); in the menu the d-pad moves, A picks, B goes back, Start resumes |
| Back | the status / inventory screen |

The two used to be the other way round (Start the status screen, Back the pause); #139 swapped the
defaults so Start opens the menu as on every console.  The web build, which has no in-game menu,
keeps the old pair, and `pad.menu` / `pad.pause` in `zeliard.ini` rebind either.  Under **Modern
controls** (next section) the controller takes the Xbox-style set instead.

### Modern controls (#154)

`modern_controls=0|1` in `zeliard.ini`, `--modern-controls` / `--no-modern-controls` /
`--modern-controls=0|1`, Game → **Modern controls** in the menu; **on by default on Android**, off
elsewhere.  It is separate from Modern UI (`modern_ui`, the prompts and the keyboard-free strip):
either can be on alone.  Off, every input is exactly what it was.

**JUMP is its own input, and Up no longer jumps.**  Up still enters doors (and the locked door's
message, and the side step towards a door one column off), climbs ladders and vines, rides
elevators and, with Down held, is the combo's upward slash; it just never starts a jump.  The
switch is in the engine (`Game.modern_jump`, `physics.c` `modern_dirs` / `up_without_jump`): a
runtime setting the live input path sets every step, never saved (`savestate.c` writes neither
field, so save states and `.usr` files are unchanged), and 0 in every headless, `--trace`,
`--script` and `--screenshot` run.  With it off, `hero_input` is the original's code path.  With it
on, the input the original's dispatch (6343) sees is:

| held | the original's dispatch gets | so |
|---|---|---|
| JUMP | Up (+ Left / Right / Down as held) | the original's jump, jump-walks and variable height; JUMP never enters a door, mounts a ladder or rides a lift |
| Up alone, at a door, a lift or a ladder | jump_up's own steps without its rise: door_check, elevator_up, ladder_mount | the door, the lift, the climb (Up while already on a ladder is the original's, unchanged) |
| Up alone anywhere else | nothing | no jump, and a jump in progress is not carried on (it stops rising as on a release) |
| Up + Left / Right (not on a ladder) | Left / Right | a walk, not a jump-walk |
| Up + Down (the combo, SWIPE) | Up + Down | the original's: no jump, no crouch, an upward slash |

The edge cases: Up with a sword press (and no JUMP) is the upward slash with no jump (`6ED6` reads
the Up bit); JUMP + Attack is a plain slash in the air, JUMP + Up + Attack the original's jumping
upward slash; JUMP on a ladder does nothing (the original's Up there climbs, which Up still does);
Up next to a ladder steps towards it as the original does (`ladder_mount`'s side steps) but without
the jump the original adds; an elevator at the top of its travel takes Up and does nothing, where the
original would jump.  In a town there is no jump: Up is the door, and JUMP is **OK** (the sword bit:
talk, pick a shop row; pad A), except in the sage's name box where A is already Enter
(`autoatk.c` `ctl_jump`).  The status screen and the shops read the directions as before.

**SWIPE** is the combo (`autoatk.c`): Up+Down held and the sword pulsed, the upward slash without a
jump or a crouch; the touch SWIPE button and pad Y run it, and key A as before.  **In the air** (#158)
SWIPE is the **downward thrust** instead: Down + the sword *held*, for as long as SWIPE is held, with
no pulse and no re-trigger (Left / Right still steer; a held Up is dropped).  The thrust (6E45) reads the
button's level, so the combo's pulse made it flicker on and off every other frame.  "In the air" is
`hero_airborne()`, the thrust's own test on state the host already reads after each step: `vstate` not
on the ground (rising, falling or knocked back), no conveyor, and not on a ladder (climbing keeps the
combo).  It is host-side only (`swipe_air()`, before `autoatk_step`, in the cavern's live input path),
so headless runs, `--trace`, `--script` and the scenarios are untouched; with Modern controls off SWIPE
is the combo in the air too, as before.

**The controller** (Xbox layout; a `pad.<action>` line in `zeliard.ini` still wins over these):

| button | action |
|---|---|
| D-pad / left stick | move; Up enters doors, climbs, rides lifts (never jumps) |
| A (bottom) | **JUMP**; in a town OK |
| X (left) | **attack** (the sword) |
| Y (top) | **SWIPE** (the combo; in the air the held downward thrust, #158) |
| B (right) | **magic**; Modern UI's prompts read it as BACK |
| Start | **the status / inventory screen** (START, the old Enter) |
| Back / View | **the in-game menu**; Back again (or Start) closes it |
| RB | fast-forward (held) |

On the keyboard JUMP is **D** (`key.jump`), read only under Modern controls; the rest of the keys
are unchanged (Up stops jumping, as on the pad).

**Where ESC, ENTER, SAVE and LOAD went** (the modern touch look, on under Modern UI or Modern
controls; the classic overlay keeps them when both are off):

| was | now |
|---|---|
| ESC: the menu / pause | the **⚙** gear (pad Back) |
| ESC in a cutscene: skip it all | the gear; any other control or a tap skips one act (as Space) |
| ESC in the F7 / F9 / sync dialogs: cancel | the gear; under Modern UI also MAGIC (BACK) |
| ESC in the map viewer | the viewer's own X (it takes the fingers while up), pad Back |
| ENTER: the status / items screen, and closing it | **START** (pad Start) |
| ENTER in a dialog: OK | START (it reads OK); under Modern UI also ATTACK |
| ENTER in the sage's name box (Modern UI) | START, reading OK |
| ENTER on the pause: resume | the menu's Resume, the gear |
| SAVE / LOAD (quick save / load) | the menu's main page: the square at the right end of **Save state** (gold, arrow into a tray) / **Load state** (teal, circular arrow) (2 taps: gear, the square, #160; a quick save over a quick save takes a second tap to confirm, #163); the rest of the row opens the page with the slots |
| SPD (the F9 dialog) | the menu's Speed row; the strip's − / + with **Speed buttons** on |
| F7 (Restore Game) without a keyboard | the menu's main page: **Restore game** |

Shops, NPC dialogue and the status screen never read ESC or ENTER as such: they take the sword,
the magic and the stick (ATTACK / MAGIC / the stick on touch), and the status screen opens and
closes on START.  The ending reads Space / Enter like any act, so any button or tap does it too.

**Determinism.**  The scenarios feed raw input scripts to a headless engine; the headless and
`--trace` paths never read the toggle, the pad or the touch controls, and `Game.modern_jump` stays
0 there, so all 86 scenarios trace byte for byte as before with the toggles off and on (traces and
PNGs `diff -r`ed against the previous build).  `test_physics` covers the engine switch (on the
synthetic maps and on MP10's door and elevator), `test_config` the toggle, the menu rows and
`ctl_jump`, `test_touch` the modern look.

### The status screen (select.bin)

| key | action |
|---|---|
| Left / Right | move the cursor along the row (`SELECT-MAGIC:` / `WEAR:` / `USE:`) |
| Up / Down | change row |
| X (or Ctrl) | on the `USE:` row only: drink the potion under the cursor |
| Enter | close |

### Shops (kingpro / armrpro / drugpro / churpro / innapro / bankpro / kenjpro)

| key | action |
|---|---|
| Up / Down | move the red menu cursor (or scroll the list) |
| Space (or X, Enter) | select / advance the text a page |
| C (or Alt) | cancel — the same as picking "Go outside" |

The shops and sages print their text a glyph at a time and pause for their animations, as the
original does.  **Fast shops & talk** (below, under Fixes) types the text 3 times as fast, a blip
for every letter still, and runs the waits faster.

### The in-game menu (Esc)

Issue #139 step 1 (`menu.c`, `menu_sdl.c`, `menufont.c`; design in `docs/INGAME_MENU.md`).
**Esc**, the Android **Back** button, the controller's **Start** (**Back / View** under Modern
controls, #154) and the touch overlay's gear (and Esc pill, in the classic overlay) open a menu over the paused game; it replaces the pause that only showed in the window
title.  It opens on **Resume**, so Esc then Enter (or Esc twice) still resumes, and **Q** still
quits while it is up -- unless it was closed with Esc / Back on another page or row: it then
**reopens where it was closed** (#163, below).  Pages:

| page | rows |
|---|---|
| (main) | Resume · *Speed (Modern UI only)* · Save state › [SAVE] · Load state › [LOAD] (split rows, #160, #163, below) · Restore game (F7, #154) · Display › · Audio › · Game › · Fixes › · Controls › · Map · Legend › · Quit › |
| Save state / Load state | Quick save (load) and slots 1-9, each with its time or *empty*; the same files as Ctrl+. / Ctrl+1-9 and Ctrl+\ / Alt+1-9.  Picking one resumes and the save / load runs at the end of that frame, as the keys do; empty slots, and anywhere the keys would be refused (a shop, the status screen, a dialogue), are dimmed |
| Display | Filter (F3), Zoom (Z: on / off, or the four levels in the wide view), Widescreen (W), Smooth scrolling (T: Off / Camera / Full / Soft / Hybrid), Lock step to display (#161), Split step (Off / Sprites / Wipe, #143, #161), Aspect (4:3 / 1:1, live), Fullscreen (F11, desktop only), Orientation (Portrait / Landscape, mobile only, live), Video driver (*next start*) |
| Audio | Music (F1), Sound effects (F2), Sound device (AdLib / PC speaker / Tandy, *next start*) |
| Game | Speed 0-9 (the F9 digit, live; left / right step it; saved as `speed=`, #145), Modern UI (#152), Modern controls (#154), and the attack shortcuts |
| Fixes | opt-in fixes of the original's own bugs and changes to its pacing (#144), all off by default: Feather to last sage (#150), Fast shops & talk (#148), both below |
| Controls | desktop: every action and its keys, generated from the live binding table (so a `key.*` rebinding shows); mobile: on-screen controls Auto / On / Off, size, height (Lowest .. Highest, `touch.height`, #157), Buttons row (Top / Bottom, `touch.pills`, #160), opacity, vibrate on press, Speed buttons (the touch − SPEED + strip under Modern UI, off by default, `touch.speed_strip`, #154) |
| Map | the M viewer (caverns only) |
| Legend | the compendium (L, #149, below): Items › · Weapons & shields › · Spells › · Towns › · Bosses › · Enemies › · Hide unreached |
| Quit | *Quit the game?* — *No, keep playing* (resumes, #163) first, then *Yes, quit* |

Every row calls the function its hotkey calls, so a change applies at once and is remembered in
`zeliard.ini` exactly as the hotkey's is (at exit); the menu's own additions are `touch=auto|on|off`
plus `touch.size` / `touch.height` / `touch.pills` / `touch.opacity` / `touch.haptics` / `touch.speed_strip` / `orientation=portrait|landscape`, `modern_controls`, `fix_feather` and `fast_talk` when changed there, and a video driver or sound device picked for
the next start.  Two layouts, `--menu-layout desktop|mobile` (Android defaults to mobile):

* **desktop**: a compact centred panel, the hotkey next to each row, ◂ value ▸ choices; arrows /
  Enter / Backspace (up a page) / Esc (close), Home / End / PgUp / PgDn, mouse hover and click (right
  click = up a page, the mouse's Back button = close, wheel scrolls, a click outside the panel closes);
* **mobile**: touch first, in the navy / gold / teal of the shipped Zeliard apps: big pill rows, a
  round back button, switches, arrow buttons and draggable sliders, a page that scrolls under a
  finger; anchored low in portrait (the paused picture stays in view above it), a capped column in
  landscape.  The touch controls stay drawn under it but take no fingers while it is up.

**Save state / Load state are split rows** (#160, `MK_SPLIT`; they replace #154's separate Quick save
and Quick load rows, in both layouts now).  Most of the row opens the page with the slots (›); a
square at its right end (#163: a save icon and a load icon, below) does a **quick save** / **quick load**
(the Ctrl+. / Ctrl+\ slot) and resumes.  The quick slot's time (or *empty*) is shown in the row,
right-aligned before the ›, smaller when it has to be; the Load square is dimmed while there is no
quick save, and the Save square wherever saving is refused.

* touch / mouse: tap the square for the quick action, anywhere else on the row for the page; the
  mouse hovering the square focuses it;
* keys / pad: on the row, **Enter** / **A** opens the page and **Right** (d-pad right) moves the focus
  onto the square (a gold ring), where **Enter** / **A** does the quick action and **Left** comes back;
  **Up** / **Down** leave the row on its main part.  With the square dimmed, Right opens the page as
  on any submenu row.  The desktop footer says which (*Enter: open   Right: quick save*).

**The two squares cannot be mistaken for each other** (#163).  Quick **save** is a gold arrow
pointing down into a tray, on a warm brown square with a gold-brown edge; quick **load** is a teal
circular "restore" arrow (anticlockwise, back in time) on a deep teal square.  On the phone layout
each square also has its name under the icon, *SAVE* / *LOAD*; the focus ring and the quick slot's
time in the row take the square's colour (gold for save, teal for load); a dimmed square is grey.

**A quick save that would overwrite the quick slot asks twice** (#163).  The first tap (click,
Enter / A on the square) only **arms** it: the square turns red, the row reads *Tap again to
overwrite* (*Click again*, *Enter again*, *A again*: whatever armed it), and a red bar along the
square's top runs out over **2 seconds**.  A second press within that time saves; the bar running
out, any other key or button, the focus moving, or the menu closing disarms it.  With the quick slot
empty there is nothing to lose and one press saves, as before.  A tap-twice confirm rather than a
press-and-hold: nothing else in the menu is held (every row acts on a tap), a hold is invisible
until you know it is there, it needs a finger kept still on a list that also scrolls under a drag,
and the same two presses work unchanged for the mouse, the keys and the pad.  **Quick load has no
guard**: it destroys nothing on disk (the quick slot is still there afterwards), it is the one-press
panic button the touch QLOAD pill and Ctrl+\ already are, and the accident #163 was about -- tapping
save when load was meant -- is now prevented by the shapes and colours on one side and the confirm
on the other.  The Save page's slot rows stay one press: they are a deliberate page away.

**Close, Back and the remembered place** (#163).  Two different things leave a page:

| input | does |
|---|---|
| **Close**: Esc, Android **Back**, the pad's **Back / View** and **Start**, the mouse's Back button, the gear / pause key again, a **tap or click outside the panel**, L in the legend | closes the menu from any page and **remembers** the page (the whole page stack), the focused row (on its square too, never armed) and the scroll; the next Esc / Back / gear / Start **reopens right there** |
| **Back**: the round ◂ in the title bar, **Left** or pad **B** on a submenu, Backspace, the right mouse button | goes **up one page**; on the main page it closes, remembering the row |

The remembered place is **reset to the main page** (the next open is on Resume) after an action
that leaves the menu: **Resume**, a **save** or **load** (a slot or a quick square), **Restore game**,
and **No, keep playing** on the Quit confirm.  **Map** keeps it: close the map and Back reopens the
menu on the Map row.  The two sub-dialogs:

* the **Quit confirm** is a question, not a place: Close there means *No, keep playing* (it resumes
  and forgets, so a reopen never lands on *Quit the game?* one Enter from quitting); Back (◂, B,
  Left, Backspace) goes up to the main page, on Quit;
* the **legend** is reading: Close keeps the page and the entry (look at the game, Back, read on);
  Left / Right there jump between entries and only go up from the first one, B and ◂ go up.  The L
  key opens the legend fresh (its main page) whatever was remembered, and L again closes it,
  remembering, like Esc.

If the rows changed while it was closed (Modern UI turned off, a slot emptied, the legend rebuilt
from the record) the cursor is kept in range and on a row that can be focused.  One habit changes:
Esc then Enter resumes only when the menu was last left on Resume (or by an action); **Esc twice**
always resumes.

The text is the public-domain X11 8x13 bold font (`menufont.c`, generated by
`tools/gen_menufont.py`), drawn from a texture atlas at an integer scale.  Presentation and input
only: the engine never sees it, and it cannot open under `--trace`, `--headless` or the harness.
**The web build has no in-game menu** (compiled out with `__EMSCRIPTEN__`): Esc keeps the plain
pause there and the page's HTML settings panel stays.

### Fixes (opt-in, #144)

Bugs of the original game itself.  The port reproduces each one by default (the harness compares
it with the original), and fixes it only when asked.  Each fix is a row of the menu's **Fixes**
page, a command-line flag and a `zeliard.ini` key.  A headless or `--trace` run ignores the ini,
so the harness never sees a fix unless the flag is given.

* **Feather to last sage** (`--fix-feather`, `fix_feather=0/1`; #150).  The shop sells the Kioku
  Feather as "return to the last sage".  The original sends the hero to `[C5]` (fight.bin
  `99E5`), and nothing writes `[C5]` before the ending.  So the Feather always lands in Muralla,
  Marid's town (docs/TOWN.md §12.4).  With the fix, it goes to the town of the *furthest* sage the
  hero has spoken to: the last bit set in `[E5]` (0x80 Marid … 0x01 Indihar), which kenjpro sets on
  the first talk with each sage.  With no sage met yet, or after the ending (`[C5]` = castle), it
  falls back to `[C5]`.  The hero arrives at the town's start column, as the original's Feather
  does in Muralla.  The destination is worked out from the save, with no new state, for three
  reasons.  The `.usr` file is the 256-byte page, and save states carry the same page, so neither
  format changes.  A save made with the fix on is byte-identical to one made with it off.  And
  turning the fix on or off takes effect at once, on old saves too.  The cost is that a hero who
  walks back to an earlier sage still flies to the furthest one: "last" means last in game order,
  not most recent.  The death return reads the same `[C5]` and stays as the original has it.
  `--sages HH` sets `[E5]` for a test save.
* **Fast shops & talk** (`--fast-talk`, `fast_talk=0/1`; #148).  Not a bug: the original's pace.
  A shop or a sage prints its text a glyph every 6 ticks of the 236.7 Hz clock (25 ms), so a
  page takes several seconds, and the walk-ins, the inn's night, the smith's hammer, the church's
  heal, the bank's coin count and the pauses between lines are timed waits.  With this on:
  * the text still types out, 3 times as fast: a glyph every 2 ticks (8.5 ms, about 118 a
    second) instead of 6 (#155; #148 first put a page up at once, which lost the typing and its
    sound).  Every glyph is drawn at its own tick and its picture goes out at the next display
    refresh (a 60 Hz screen shows two letters a refresh, a 120 Hz one about one), so vsync never
    holds the printer back.  Every letter's blip (effect 05) is still played and heard on its
    own: the blip outlasts 2 ticks (AdLib keys its note for 17 ticks, the speaker sounds for 4),
    and a request on a blip that is still sounding starts no new attack (the OPL2 sees no new
    key-on), so at this rate the original's one-slot `FF75` would run the letters into one tone.
    `audio_sfx_pace` queues the printer's blips in the sound driver, starts one every 2 ticks
    however the audio callback's chunks bunch them, and cuts each a tick before the next: 2 ticks
    is the fastest rate that leaves a tick of silence between two letters, hence 3x and not 4x.
    The player still presses to turn each page, and a press must still be a new one, so a key
    held from the last page does not skip the next;
  * the shop's other waits, its animations and the dissolves (`[2040]`, into and out of a shop
    and into a cavern) run 4 times as fast;
  * the waits for a key keep their speed: the menu cursor's slide and a held direction's repeat
    (7344), the bank's amount entry and the sage's name entry are as the original has them.

  The town's own talk (an NPC's box) is already put up whole by the original (town.bin 6478 has
  no per-glyph wait), so only the shops and sages change.  It is pacing only: **the engine runs
  every tick and every frame it runs without it**.  Every tick still steps the shop's `[A002]`
  hook, whose portrait blinks call `krn_random`, and the trace's frame count is the same.  So the
  random number stream, `[FF50]`, every price, the stock and the outcome of every choice are the
  original's; only the real-time waits between those frames shrink (shop_pace, side_town and
  town_present in main.c, steered by `Shop.in_text` / `Shop.in_input`).  Under `--trace` and
  headless the toggle changes nothing at all: the 86 scenarios give byte-identical traces and
  PNGs with and without `--fast-talk`, and the trace's effect list (`sfx`) is the original's: the
  pacing of the blips is the sound driver's (real time only), not the game's.

### The legend (L, #149)

A reference built from the game's own tables, opened with **L** (`key.legend`) or the menu's
**Legend** row; L again, Esc or Back closes it.  It is the in-game menu, paused, on six pages of
its own, so it scrolls and takes the keys (Up / Down, PgUp / PgDn, Home / End), the pad (the
d-pad, LB / RB a screenful) and the fingers (drag, tap) in both layouts.  **Left / Right jump from
entry to entry.**  The model is `legend.c` (SDL-free, tested by `test_legend`); the rows are
`MK_INFOLIST` rows whose kind (heading, row, running text) comes back from the host.

| page | what it lists | where the numbers come from |
|---|---|---|
| Items | the eight potions: effect, price in every town that stocks one, the shopkeeper's own description; the key items and what wearing them does | drugpro B08A / B10C / AB3A; select.bin A452.. (effects, as status.c ports them) and A520 (Holy Water); select.bin AAF3 and fight.bin's 9A1E messages (names); physics.c / combat.c (what the shoes do) |
| Weapons & shields | attack (base + level/2, and yours now), durability, the Holy Water refill, the shield's touch-damage divisor, prices per town, descriptions | armrpro AD05 / BAA7 / B3DE / A6BF; fight.bin 98B8 and the 75E2 / 8556 rules |
| Spells | damage a hit, the sage who teaches it, charges at the start, level 8 and level 16 (and yours) | select.bin AAB8; fight.bin 98BE; kenjpro ACBD / A380 |
| Towns | each town's shops from its own doors, the new-game stock with prices (sold-out marked), the inn, the church, the bank's rate, the sage and his level cap | the town maps' C004 / C006 / C009; STDPLY.BIN; innapro A2D1; bankpro A8FA; kenjpro A2AC / A28C |
| Bosses | HP, EXP and almas, the room, what each weapon and spell does to it at your level, what the room holds afterwards | each overlay's `[A002]` block; the boss rooms' level records; the boss_*.c damage rules (addresses quoted); mapview.c's item labels |
| Enemies | per cavern: HP, touch damage, EXP and the four drops of every enemy placed there | each cavern AI's A008 / A010 / A006; the system maps' object records; the starting HP is code (ai_eaiN.c, quoted in legend.c) |

**Hide unreached** (`legend_hide=0/1`, on by default) leaves out what the save has not reached,
read from the 256-byte record only: a town once its sage is met (`[E5]`), the hero is in it or
will return to it (`[C4]` / `[C5]`), or something was bought or sold there (the stock masks differ
from STDPLY); a boss once its room's own "beaten" pokes (72F1) are set, or while the hero is in
the room (Alguien's room pokes nothing: its exit door's flag, `[45]` bit 6, stands in); a cavern's
enemies once the hero is in it or the boss of it or of the cavern before is beaten; a spell once
learned (`[BB..]`); a key item once carried.  Hidden entries are counted at the end of the page.
The names the game never gives (its cavern enemies) are the port's descriptions, and say so.
Presentation only: the legend reads a copy of the record and never touches the engine, and the
86 scenarios trace byte-identical with it in the build.

### Save states (anywhere the game is not in a menu)

| key | action |
|---|---|
| Ctrl+. | **quick-save** to `quick.zst` |
| Ctrl+\\ | **quick-load** `quick.zst` |
| Ctrl+1 … Ctrl+9 | **save to slot N** (`slot1.zst` … `slot9.zst`) |
| Alt+1 … Alt+9 | **load slot N** |
| Ctrl+Keypad 1 … 9 / Alt+Keypad 1 … 9 | the same slots from the keypad (a browser keeps Ctrl/Alt+digit for tab switching, but not these) |

These match the wasm / DOSBox-X builds' quick keys.  The files live in
`SDL_GetPrefPath("awkto","zeliard")/states/` (`~/.local/share/awkto/zeliard/states/`
on Linux); a headless build, or one where SDL cannot name that directory, falls
back to a `states/` folder beside the game files, and `--state-dir DIR` overrides
both.  A save or load only happens at a **frame boundary**: the key is remembered
and the state is written or restored at the end of the frame, never mid-step, so
the engine cannot be captured in an inconsistent state.  While a shop, the
status screen, a dialogue box or the Tear cutscene owns the frame loop the
request is refused (their cursor is not part of the state), with a message over
the picture.  A successful save or load shows the same kind of short
confirmation — "Saved slot 3", "Loaded quick save", "No save in slot 5",
"Save incompatible" — drawn over the game picture by the presentation layer, so
the engine framebuffer `make verify` diffs is never touched.  Loading restarts
the map's or town's own score, because the music position is not part of the
state.  The headless equivalent is `--state-inject save:N[:slot]` /
`load:N[:slot]`, which queues the same request at trace boundary N.

Command line: `--dir GAMEDIR`, `--map N` (system map index, 0 = MP10 … 0x1E = MPA0),
`--pos COL ROW` (hero top-left map cell), `--town N` (start in town N: 0 cmap, 1 mrmp
Muralla, … 9 esmp), `--speed N` (FF33 speed; a window's default is `speed=` from the config, else 4 = the digit 6, 67.6 ms/frame; headless runs 5 = 84.5 ms/frame), `--scale N`,
`--aspect 4:3|1:1` (the driver's 4:3 display shape, or square pixels for
pixel-peeping), `--filter integer|sharp|smooth|scanlines|soft-scanlines|crt|crt-curved` (default
`sharp`; F3 or V cycles it — presentation only, the framebuffer is untouched),
`--headless`, `--sword N`/`--shield N`/`--level N`/`--life N`/`--gold N` (write the
player record directly; the shops do it properly), `--name NAME` (the NAME.USR the
sage's "Record Experience" writes), `--save NAME` (write NAME.usr for the state the
rest of the command line sets up and exit — kenjpro A862 without walking to a Sage)
and `--load NAME` (town.bin 7592: restore the file, and with no `--town` resume in
the town its `[C4]` names at the column `[80]`/`[83]` name),
`--screenshot N FILE` (dump after N rendered frames),
`--script "R6 U3 .6 XL2"` (headless input: hold Right 6 frames, Up 3, idle 6,
sword+Left 2; letters U D L R, X = sword, M = magic combine, `.` = nothing),
`--frames N`, `--sound` (log every FF75 request), `--verbose` (per-frame state line).
Sound: `--no-music` (no audio at all), `--speaker` / `--tandy` (the PC-speaker or the
Tandy / PCjr SN76496 back end instead of AdLib; `--audio adlib|speaker|tandy` is the same
switch by name, and the `audio=` key of `zeliard.ini` remembers it), `--music N` (pin one score, 0-13 in the `9E53` order `mgt1 ugm1 mgt2 ugm2
mus1..mus8 mbos mmao`; `-1` = effects only) and `--dump-audio FILE.wav` (render the
sound to a 16-bit mono WAV instead of a sound card — deterministic, works headless).
**F1** toggles the music and **F2** the sound effects, as STICK's own hotkeys do.
`--script` only takes effect together with `--headless` (or `--screenshot`).
Cutscenes: `--intro` / `--no-intro` force or suppress the opening demo (the
default is to run it only on a plain interactive launch, which is what GAME.BIN
does when it was given no command-line argument — anything that names a start
state or a scripted/headless run suppresses it), `--intro-act N` plays one act
of opdemo on its own (1 = prologue + demon + title, 2 = the STAFF credits, 3 =
the storm demo), `--ending` plays enddemo, `--cutscene-frames N` stops one after
N rendered frames and `--gd-art NAME OUT.png` renders one intro/ending resource
the way `tools/grp2png.py` does.  During a cutscene **Space** or **Return**
aborts the act, exactly as `[FF1D]` / `[FF29]` do.
`--town-col`, `--town-scr`, `--town-anim` and `--town-npc` place the town hero and an
NPC exactly; `make verify` uses them.  `ZEL_SHOP_DEBUG=1` in the environment logs
every shop text opcode with the text printed so far.

Default start: the position the DOSBox recipe (docs/DOSBOX_RECIPE.md) ends in — hero
top-left at map (61,7) of MP10, standing in the MURALLA door (scroll_col 45,
scroll_row 61).  The map header's own start (26,16) is a different entry; use
`--pos 26 16` for it.

## What is implemented

* `sar.c` — .SAR reader and the 8-opcode RLE decompressor (kernel 0D9D), AL=2
  containers (plain / two-variant).  Reads `zeliard/ZELRES*.SAR` directly: no asset
  pipeline, no converted files.
* `gfx.c` — the 64-entry MCGA DAC (GAME.BIN A41B), 48-byte PC-88 cells packed to 8×8
  6-bit pixels ([0x2044]), 32-byte 2-bpp sprite cells with the gfmcga outline mask,
  MPPx + DCHR tile banks (DCHR at slot 0x40), fman.grp frame maps (91 × 3×3, bit 7 flip),
  the **interleaved** enemy-bank request table (9D8D: 0 ENP1, 1 CRAB, 2 ENP2 … 14 ENP8),
  **`mole.bin`** (ZELRES2[7]) — the screen furniture GAME.BIN far-calls once at boot
  (`A178..A18D`) and nothing ever redraws, which is why neither engine owns any of
  it: four RLE'd two-plane pictures (`0x0E` the 224x13 strip above the playfield,
  `0x34`/`0x55` the 48x200 stone frames, `0x80` the 224x42 grey HUD panel with its
  three white item-slot frames) blitted by the mode-4 entry at `0x24B` through the
  16-entry pair table at `0x2AE`, plus the two 8x5 cyan marks `0x38C` ORs on at
  (8,47) and (304,47) — and **`encnt.grp`** (ZELRES3[55]), the "ENCOUNTER!" card,
  laid out by gfmcga `[301C]` (`0x4518`) as 28x5 eight-pixel cells at (48,40) from
  the 140-byte map inside gfmcga.bin at `0x4588`, two bits a pixel through `0x4092`
  (`0` transparent, `3` -> `[4FF6]` = 0x12, `1`/`2` -> `[4FF5]` = 0x10).
* `map.c` — .mdt decode (header, column-major RLE stream, fixture lists A/B/C with the
  fixture-C variant/limit words, door table C00A, patch list C00C, object table C010) and
  the STICK.BIN system-map table (map index → archive/resource).  `map_apply_patches`
  is the 6BFC conditional-poke engine: the pokes are applied to the raw .mdt and the
  map is re-parsed.
* `physics.c` — port of the hero/camera part of `src/fight.c`: 36×64 ring with the
  original single-wrap pointer arithmetic, `passable_wall` / `passable_body`
  classification, the 3-step horizontal test, turn-before-move, rise/fall 1 row per
  frame, floor rule with the 1-cell-gap walk-over, air control, landing crouch,
  ladders, conveyors, updraft/current tiles, cavern-7 one-way walls, ice slide,
  wall unstick, camera catch-up, door arch + letter written into the ring (78DD),
  hazard tiles, the door check (7A83) with real transitions between cavern maps and
  the hand-off to the town, **elevators** (7FDC/8074: the fixture-A platform and the
  hero move a row on Down/Up when the cells beyond are empty), **fixture-B gates**
  that sink under the hero's weight (818E), **fixture-C moving platforms** that
  patrol between their two limit columns at full or half speed and carry the hero
  (81AE/8244/8299), **locked doors and keys** (7E15: a key is spent, the letter's
  bit 7 is set and the door's story flag is OR-ed into the player page), the
  **26-frame walk-in** after a transition (7C6E) and the **message box** with
  fight.bin's own strings (the 9A1E table) and its 32-frame lifetime (7210).
* **The walk-in's picture (#117).**  Every cave mouth, door and restart plays fight.bin's `7C6E` walk-in:
  26 passes, each drawing the hero's walk frame 8 px further (3016/3020, shield and sword arm included),
  waiting a frame (`7F82`) and blanking the 8 x 24 strip behind him.  The picture behind him is not black:
  gfmcga `[301E]` (4614) has just painted a 28 x 18 cell backdrop from roka.grp (`gfx_load_cavemouth`: the cell
  map is gfmcga's own 473B, the cells go through `[2044]`) over the playfield, every colour remapped by `[46D4 +
  2*AL]` (`gfx_mouth_remap`, AL = the door letter & 7, 0 at a town's cave mouth), and the HUD is still the
  screen he came from (PLACE of the old map, no ENEMY gauge: 6185/6C55 run on the restart after it).  The port
  drew the hero on black, started the encounter card's twelve flashes before the walk instead of after it, had
  no walk for a door into a town or an [E6] room, and killed a [49] hero before it.  `walk_*.png` in the
  traces make it diffable (docs/HARNESS.md section 4).
* **The dissolve and the fade into a building (#118).**  town.bin `6E7E` run_shop pokes `FF24 = 4`, loads the
  overlay, then `6E9B` calls video `[2040]` (gmmcga `2130`): eight passes with the masks `01 03 07 .. FF` (`218D`),
  each rotated along the row (`rol`, `ror` on the odd rows, three bits back per row) and each set bit zeroing a
  playfield pixel, a `1F40`-iteration delay after each (`2184`), and only then `6EA0` `int 60h AX=1`.  The music
  driver meanwhile ticks 118 times a second, so with `FF24 = 4` the attenuation `FF25` rises by 4 every 4 ticks
  (msd.c `msd_driver_tick`, every back end: STD, ADLIB, JR) under the dissolve before the stop cuts it.
  `render_dissolve_pass` is the driver's loop on the pair buffer; `town_dissolve` plays the eight passes over
  the town screen (`Town.dissolve` = passes applied, redrawn from state each frame), one presented frame
  (84 ms at the default speed) per pass.  The shop's screen is a buffer of its own, so its dissolves are
  destructive like VRAM (`shop_dissolve`): every overlay's exit (`A055` king/omoya/sage, `A068`, `A0A8`, ...),
  the inn's night (`A12A`, followed by the redraw `A15C` the port lacked) and the armourer's repair (`A716`).
  The sage's death entry `6191`/`6196` dissolves (over a black playfield: the cavern's own `99A8`, the
  dissolve after the death blink and `int 60h AX=1`, has just blanked it and the town is not drawn yet) and
  stops the music too; the port used to leave the score playing there.  The same `[2040]` runs at `7033`
  (a town's cave mouth, over the town), `99A8` (death, over the cavern, hero as the last blink frame drew
  him) and select `A5A9` (the Kioku Feather: `FF24 = 8`, 120 ticks, then the dissolve over the status
  screen).  Not ported: `6FE5` (the doorway to the past, which is not implemented at all).
  `dsv_*.png` in the traces make every pass diffable (docs/HARNESS.md section 4).  The other drivers'
  dissolves (CGA `2124`, EGA `214E`, HGC `2143`, TGA `2124`) use their own byte masks; the port runs the MCGA
  one on its pair buffer for every `--video`.
* `enemy.c` — the C010 object table: a live copy per map load, the per-frame enemy
  pass (8D19) with ring markers, the pending-hit → stun conversion (8DB9), the death
  animation (90E6), removal (914C), the off-screen respawn attempt (94FF) **including
  the tall (2×4) spawn path** (both records placed, class+1 for the lower half), and
  the item state machine (8E14: corpse fade, flash, chest, coins, keys, potions,
  shoes, the Hero's Crest).  It reads the AI overlay's data tables straight out of the
  original image via the **correct** interleaved request table (9CBC: 0 EAI1, 1 CRAB,
  2 EAI2 … 14 EAI8) — EXP `A008`, contact damage `A010`, drop lists `[A006]` and the
  5-byte sprite frames `A030`/`A070`.
* `ai.c` — the fight.bin services the overlays call (vector table 6000): the eight
  steps with the ring-edge refusals, the eight 2×2 probes, `cell_passable_ai`,
  `ai_on_hazard`, `map_col_to_ring`, `find_spare_object`, `ride_current`, `KRN_RANDOM`,
  plus the helpers every overlay carries its own copy of: `hero_dir`, the 2×4 "tall"
  steps (A653/A549/A5CE), `tall_sync` and the two tall hit paths.
* `boss.c` / `boss.h` — **the boss protocol** (docs/ENEMIES.md §1/§3): the `[A002]`
  info block (+0/+2 start cell, +3 HP, +5 EXP, +7 camera column, +8 knock-left,
  +9 name record, +B gold), the encounter card's 12 half-flashes (6078/60E6),
  the AI called **once per frame** instead of per enemy (8D1D), the per-frame
  read-back of the pending-hit bits and rebuild of the whole C010 list from the
  overlay's part buffer, the ENEMY HP bar through the video-slot semantics of
  docs/VIDEO_DRIVERS.md ([2012] trough at (50,174), [200A]/[200C] bars at
  (84,175), `value/8` px capped at 100), the 40-frame death (`boss_dying` →
  `boss_defeated`), the reward (71CC: EXP `[A002]+5`, gold `[A002]+B`, gated on
  `EDA0`) and **`post_boss_transition` (72F1)**: the level record's +6/+7 banks
  are swapped in, `FF34` is cleared, the `{u16 ptr, u16 val}` pokes at +8 are
  applied to the map image *and* the player page, and the exit door is moved to
  the hero's column (`scroll_col + hero_scr_col`, +9 when the ring cell 5 to his
  left is not empty).  Knockback obeys `9F01`.  Eight of the eleven overlays also
  set `hit` bit 5 on every part they emit while their own hit variable is set
  (`boss_hit_flash`; CRAB `A6BC` and its seven cousins), which `sword_apply` reads
  as "already struck" — so the blade lands on a boss every *other* frame at most.
* `boss_crab.c` — **Cangrejo**, cavern 1's boss, ported line by line: the pose
  matrices read out of the image (`[A70A]` → the 6×10 walk matrix A71E and the
  jump matrix A75A), the every-second-frame walk between columns 0x10..0x31,
  the 1-in-8 crouch (`A481`) → 13-step jump script (`A5F9`) → 4-pose landing,
  the dropped projectile part (class 0x35, script `A5B6`), damage ×4 / ×8 on the
  three weak points, the 2-cell hop away from every hit, and the death poses.
* `boss_tako.c` / `boss_tori.c` / `boss_zela.c` — **Pulpo**, **Pollo** and
  **Agar/Paguro** (one file: ZEL2 is ZELA recompiled).  Pulpo composes its pose
  from the 7-byte column bitmap `[A9AF+2p]` plus the `{type, frame}` word list
  `[A57D+2p]`, runs the three-stage hit reaction, the wind-up and the 24-frame
  ink cloud; Pollo composes a 9×8 pose buffer from four layers (body, head,
  wings, legs) and flies the hover / flap / dive / egg cycle; Agar builds its
  12 parts with `type` = pose and `phase` = part index and fires the two bolts.
* `boss_meda.c` / `boss_lega.c` — **Vista** and **Tarso**.  Vista composes a
  14×12 buffer from four `{u8 type, u8 frame}` layers (body, right side, the
  tentacle set picked by the hero's column, the 5-frame attack overlay),
  cruises row 7 between columns 0x0A..0x31, dives when the hero is under it and
  drops two shots on the 4th frame of its 5-frame cycle; damage is ⅛ except a
  sword ≥ 4, which is ×4.  Tarso composes an 8×8 buffer from the pose bitmap
  + byte list (bit 7 = immune and harmless), walks left on poses 1,2,3,7 to
  column 0x0E, retreats right for 20 frames after a hit before column 0x2F, and
  on pose 6 launches the projectile **part** along its 17-step path (A5D8) that
  explodes below column 0x12; damage is sword ×2, orb ×1, magic ⅛.
* `boss_drgn.c` — **the Dragon** (cavern 7).  `boss_paste` builds a 29×10 cell
  buffer out of five layers — neck+head pose (12 columns), body (11), front and
  hind legs (7 each) and tail (4) — from the image's own pointer tables; the
  parts are solid (`type|0x80`) while it lives.  It walks left one cell every
  second frame to column 0x10, picks its pose from the distance to the window's
  left edge, and from a rest pose 1/4 per frame winds up for 6 frames and then
  breathes a 13×8 flame image (class 8/9, sword-immune) for 10.  Damage is ½ for
  the sword, ⅛ for magic and orbs, doubled on the class-0 head, which also makes
  it rear up through a 7-pose reaction table and back off eight cells.
* `boss_akma.c` — **Alguien** (cavern 8), a 13×16 buffer: the body from three
  wing frames, the wing-tip patch (5×2 at buffer (3,13) / (5,13), alternating
  every other frame) and the face patch, which A570 writes as **two columns of
  one row**, not one column of two.  It flies two cells a frame along the fixed
  swoop tables A954/A969, climbs two rows a frame at each end until row 0x3D,
  turns and fires a diagonal beam of class-6 parts that grows a segment a frame
  to 8 (7 when steep) and then retracts.  Damage is the full
  `damage_for_source()` — no scaling and no weak point.
* `boss_mao1.c` — **Jashiin's appearance** (mp90).  Not a fight: a 135-byte
  script at A3BB, one byte per frame, that steps the 6×8 two-cell-spaced image
  from the human figure (class 0) into the demon (classes 1..6), shows the
  overlay's three texts, plays sound 0x38 and finally clears `[E6]` so the map
  carries on as an ordinary level.  Nothing reads the hit bits and nothing
  touches HP, so there is no death branch at all.
* `boss_mao2.c` — **Jashiin** (mpa0, the final boss), a 6×9 buffer with 14
  poses.  Phase 1 is the teleport-and-strike loop: he appears 4 or 24 columns
  along from the window, flickers in over 5 frames (immune), holds the 5-frame
  throw `{0,0,7,7,9}` or cast `{10,10,11,11,12}` — the only frames he can be
  hurt in — flickers out and stays gone until his projectile is spent.  Under
  200 HP phase 2 keeps him visible at exactly 8 columns from the hero, jumping
  the 14-frame arc at A666 when a wall stops him and throwing 1/16 per frame at
  range, and **regenerating 80 HP every 32 frames**: back at 800 he drops into
  phase 1 again.  Both projectiles are contact parts, not fight.bin shots, so
  the shield does not apply to them.
* `boss_generic.c` — the protocol-only fallback.  Nothing uses it any more; it
  is kept for an overlay index the port does not know.
* `ai_eai1.c` … `ai_eai8.c` — **all eight cavern AI overlays**, ported line by line from
  `src/ai/eai*.c` with the address tags kept: bat/snail/frog/hedgehog (1); tall plant
  shooter, blue slime, red spitting frog, bird (2); ceiling spider, red hopper,
  burrowing snake, charging beetle (3); shell crawler, dividing slime, icicle, spinning
  blade (4); tall spitter, dividing slime, turning charger, diving floater (5); tall
  ghost, flying fish, charging beast, falling rock (6); tall ranged walker, tall
  spitter, fast hedgehog (7); tall charger, walker, sentry gunner, flying chaser (8).
* `shots.c` — **enemy projectiles** (`EB80`, 13-byte records, ≤31 live): `shot_spawn`
  (vec 29), `shots_clear` (vec 30), the per-frame move/compaction (8422), the eight
  directions (85C2), scripted paths (85F2), the wall test, the hero hit test with the
  shield rules (846F/8556) and the ring-column shift on scroll (8639/864E).
  **Magic** (`EB15`): the 6-frame cast with the charge spent on frame 4 (87B0), the
  spell table 883F (spells 1-4 one bolt, 5 a 4-sprite rain, 6 a 3-way spread, 7 a
  screen-wide hit), the per-spell effect table 8AC6 (bolt lifetimes 5/10/12, spell 3's
  gravity, 2 columns per frame), hits with source `magic_sel + 1` on the 3×3 block
  (8BF7/8C4F) and the 2×2 sprite cells from 8C81/8C8D.  **Orbs** (`EB60`): the
  16-entry orbit table 8790, hit source 9, one charge per hit.
* `combat.c` — sword input (6E3B), the blade shapes from sword.grp section 0 (6F07),
  `damage_for_source` (9851), `enemy_take_damage` (97B5) with the drop roll,
  `enemy_killed` (96D5), the EXP award (96C1); hero contact damage (751F), the shield
  formula (75E2), knockback (6412) and death (98FC/99AD: EXP `127 − 2*level`, **GOLD
  cleared and ALMAS halved** as docs/TOWN.md §10 corrects, HP restored, hand-off to
  the town's Sage).
* `town.c` / `town.h` — **the town engine**: the raw width × 8 town map (level record,
  label, exits C007, doors C009, cave entries C00B, dialogue C00D, NPCs C00F, walker
  range C011, patch list C015), the cpat/mpat/dpat tile bank with its per-cell sky
  masks, block list and animation pairs (§4.1), the mman/cman NPC sprite sets and
  tman.grp hero cells (§4.2), the walk/collision model (6781/67F4/686E/6890), the
  seven NPC behaviours (6B41), NPC markers on grid row 5 (6C2B/6C4E), Space and
  auto-talk dialogue (623F/62ED, text only), doors (6E29), edge exits (6CB5), the
  conditional patch list (6AED) and the cavern hand-off both ways (6FF8 / 7DE1).
  It also carries **`ympd.bin` / `ckpd.bin`** (ZELRES2[8]/[9], docs/TOWN.md §4.3),
  the two backdrop painters town.bin parks at `(BASE+0x2000):3300` and far-calls
  with the video mode in AL — so every address in `town_load_backdrop` is a file
  offset + 0x3300.  Above ground `ympd` paints one 224x88 picture at (48,14)
  (mode-4 entry `0x34B8`); underground `ckpd` paints 224x72 at (48,30) plus the
  112x16 far strip at (48,14) that `GT_SCROLL_FAR_*` moves (`0x37F3`).  Both then
  paint the two 112x8 ground strips at (48,142) and (48,150), each duplicated to
  +112 px.  The pixel expanders (`0x34F9`/`0x383A`) give the backdrop four colours
  0/1/4/5 and the ground strips 0/2/4/6 (ympd's second half 0/1/2/3, which drops
  the last shift); the three RLEs differ per overlay (`0x335C`, `0x358D`, `0x3664`).
  The strips are stored unshifted and rolled by `scroll_col * {4, 8, 16}` mod 112 —
  Muralla's capture at `scroll_col` 179 is 88 px / 64 px along, which is exactly
  what `GT_SCROLL_NEAR_*`'s 8 and 16 px a step give, and both towns then match the
  capture over the whole screen.  Map rows 0-2 show the backdrop through each
  cell's own sky mask, the strip `GT_CAPTURE_BACKDROP` (gtmcga 3028) grabs from
  y 78..101 before the map is drawn over it.
* `text.c` / `text.h` — **the presentation layer**: font.grp (ZELRES1[12]) section 0
  (the 8x8 text glyphs, `[F500]`), section 1 (the 6x7 digits, `[F502]`) and section 2
  (the 4-px narrow label glyphs, `[F504]`), the proportional metrics `font_xoff`
  (town.bin 7B82) and `font_advance` (7BE2), and the MCGA video slots the shops
  call: `[2000] vid_window` (the 2-px frame with its 2-px diagonal corner cut),
  `[2022] vid_putchar`, `[202A] vid_puts`, `[2038]/[2010]` the narrow labels with
  their two-pixel-per-bit drop shadow, `[2030] vid_draw_digits`, `[2032]/72C7
  format_number`, gtmcga `[3016] GT_DRAW_CELL` and `[3018] GT_CURSOR`.
* `player.c` / `player.h` — the STDPLY player record.  `zeliard/STDPLY.BIN` is
  loaded at start-up (that is where the per-town shop stock masks `[C9..D1]`,
  `[D2..DA]`, `[DB..E3]` and the initial magic charges come from), `Game.page[]`
  and the engine's named members are kept in step by `player_page_push/pull`,
  and **the save file** is kenjpro A862's: `<name>.usr` = a raw 256-byte image of
  BASE:0000, no header (docs/TOWN.md §8).  `--load` is town.bin 7592.
* `shop.c` / `shop.h` — **the eight shop overlays**.  Each one is loaded raw to
  BASE:A000 exactly as town.bin 6E7E does it, and every string, name, item
  description and price table is read out of that image at the addresses
  `src/shops.c` documents, so the text and the numbers are the original's byte
  for byte; only the code around them is ported.  Implemented:
  * the **text box** (706C): the proportional printer at (56, 99), 4 lines of
    10 px, word-wrapped at 208 px, the `2F`/`0D` newline, `0C` clear, `0F`/`11`
    wait, `13`/`15` mute, the red `|` page marker at (156,139), the 10-px scroll
    of a full box, and the `FF nn` action opcodes;
  * the **menus** (751A `menu_draw_items`, 7539 + gtmcga 3805/37CC
    `menu_draw_icons` with the right-aligned 24-bit price column, 7344
    `menu_select` with scrolling, 7469 `cursor_draw`, 74D3 `yes_no_prompt`);
  * **armrpro**: the five-entry main menu, buying swords and shields from this
    town's stock bitmask with the half-price trade-in, the stock bit going back
    when an item is traded in, the Enchantment sword's uniqueness, the Tumba
    Knight's-sword lock and the Crest of Glory trade, shield repair at
    `ceil((max-hp)/2)` gold, the durability table {30,80,180,300,300,600} and
    "Explain goods";
  * **drugpro**: buy (into the five `[A6..AA]` potion slots), sell at half price
    with the item returned to the town's stock, and the descriptions;
  * **churpro**: the free heal (+8 HP every 20 ticks) and, at full LIFE, the
    magic refill; **innapro**: the per-town price (A2D1), the night, LIFE and
    the magic charges; **bankpro**: the almas exchange at the town's rate
    (A8FA) and the 24-bit balance `[88..8A]`;
  * **kenjpro**: the per-sage greeting, the first-visit spell (`[9D]`, `[BB+n]`,
    the `[E5]` bit), "See Power" with `kenj_assess`'s four verdicts, the level-up
    (`EXP_NEXT` A28C, the per-sage cap A2AC, `LEVEL_TABLE` A380, one level per
    visit) and **"Record Experience" = the NAME.USR save**;
  * **kingpro**: the script chosen by the story flags and the 1000-gold gift.
  Like the original the shop takes over the frame loop (town.bin does
  `call [A000]`), so SDL, `--screenshot` and `--script` all work unchanged; it
  draws into its own 320x200 buffer, which is what the driver's A000 is.
* `status.c` / `status.h` — **the status / inventory screen** (select.bin,
  ZELRES2[1], `src/select.c` and docs/TOWN.md §12).  Both entry vectors are here:
  `status_run_town` = `[A002]` (the potion row is disabled) and
  `status_run_fight` = `[A000]`.  It owns a 320×200 framebuffer and drives the
  caller's `present` callback itself, the way `Shop` does, so the original's
  "the overlay takes over the frame loop" shape is preserved.  The four windows,
  the three rows, the `(count)/(max)` magic line, the INVENTORY window and the
  "I have used …" box are drawn with the BASE:2000 primitives only, exactly as
  the original has to be to run under both engines.  It also carries the
  **itemp.grp** reader (`ItemPics`): the seven picture sections, the 32×16 icon
  blitter (video_mcga 2748) and the 40×18 sword blitter (254C), plus the
  driver's built-in blank slot read out of `GMMCGA.BIN` @2658 — which is what
  finally puts the sword / magic / shield pictures on the HUD too
  (`itemp_hud`).  The eight potion effects are the A452 jump table.
* `gd.c` / `gd.h` — **gdmcga** (ZELRES1[5]), the second renderer: the intro/ending
  art format and the 16x16 blend palette (docs/CUTSCENES.md §1/§3/§6).  Both
  unpackers (the `u16 nmask` + mask-bit + lag-2 2-bit XOR delta one, and the
  6/14-bit RLE that only `ttl1-3.grp` use), the 4469 pixel packer (every PC-88
  pixel becomes a 4-bit value and every pair of neighbours one MCGA byte
  `left<<4 | right`, which is directly a DAC index), the ten 16-entry palette
  records read straight out of gdmcga.bin at `4289` with
  `DAC[l*16+r] = C[l] + C[r]`, and the twenty-five vector slots the demos call:
  the 2-plane / 3-plane / plane-masked / transparent-`ao` draws with the 8-pass
  dissolve (31B4 and its two mask tables at 32B9/32C1), `gd_erase`,
  `gd_text_line` + `gd_text_scroll` (the `screen &= 0x99 | src & 0x66`
  composite that is why the pendant is drawn in colours 0,1,8,9),
  `gd_picture_box` with its 7-byte dithered left shadow, `gd_sky_dither`,
  `gd_face_eyes` / `gd_face_mouth`, `gd_tile_map` + `gd_draw_ornament_row` (the
  title screen's corner scrollwork, assembled out of `ttl2.grp`'s 40-column tile
  bank through the 25 x 34 map at opdemo `912B` and drawn as a row and its
  bit-reversed mirror), `gd_storm`, `gd_fx_sand` (all three of its tables),
  `gd_fx_recolour`, `gd_wipe` and the ending's `gd_end_open` / `gd_end_close`.
  A `GD_ART[]` table carries the geometry of all 31 resources, and
  `--gd-art NAME OUT.png` renders one of them; `tools/compare_gdart.py` diffs
  that against `tools/grp2png.py`'s reference decoder.
* `cutscene.c` / `cutscene.h` — **opdemo.bin** (ZELRES1[0]) and **enddemo.bin**
  (ZELRES2[50]).  Every script, text block, metric table and tile map is read out
  of the overlay image at run time, so the text is the original's byte for byte.
  opdemo's three acts: act 1 (the logo over the copyright line, the pendant with
  the prologue scroller composited over it, the rain-and-lightning `gd_storm`,
  the demon's face assembled out of three single planes of `dmaou.grp`, his
  typed warning with inline mouth frames, and the title screen with `zopn.msd`
  and the ornament growing in over 100 steps), act 2 (the STAFF credits over
  `zend.msd`) and act 3 (the fifteen pictures inside `waku.grp`'s frame driven by
  the 5786-byte byte script at `79C6` — a proportional-font typewriter with word
  wrap, a drop shadow, per-speaker ink, per-character click effects and inline
  `0x8n`/`0x9n` lip-sync codes that cost no ticks, which is what lets the mouth
  track the syllables).  enddemo's nine tableaux — **with** the narration
  engine `src/enddemo.c` missed (see "Corrections") — and the typewriter credits
  roll synchronised to the score through `[FF21]`, with the seven-entry scene
  table, `gd_end_open`/`close` and the two-pass `fin.grp` stencil.  Like a shop,
  a `Cutscene` owns its 320x200 framebuffer and its own 256-entry DAC and drives
  the front end's `present` itself, so SDL, `--screenshot` and `--script` all
  work unchanged.  One rendered frame is four ticks of the 236.7 Hz `[FF1A]`
  counter, which divides every wait the demos use.
* `tear.c` / `tear.h` — **rokademo.bin** (ZELRES3[0]), "a Tear of Esmesanti", and
  GAME.BIN's Tear-slot row.  Not a gd demo: it plays on the fight screen through
  gfmcga, and `fight.bin 7C18` runs it from the door handler when the door
  record's byte +8 has bit 7 set — the exit door `post_boss_transition` installs
  in every boss room, so it now plays whenever a boss room is left.  Garland
  walks thirteen steps in on `dman.grp`'s ten column-major 3x3 frame maps,
  raises the crystal and his sword (a 16x24 2-bpp picture inside gfmcga.bin at
  `4A31`/`4A91`/`4AF1`, picked by `[92]`), and the crystal flies to its HUD slot
  along the byte-precision Bresenham interpolator at `A4A3`/`A50A` with the
  sparkle frames from `4BDD`/`4CDD` over a saved-and-restored background; then
  `mfan.msd` plays, and he walks off right.  `[A0]` counts the Tears, and
  **GAME.BIN `A3A5`** finally draws the row of crystals along the top border —
  the nine slot columns come out of GAME.BIN at `A3D3` and the two 16x13 icons
  out of `GMMCGA.BIN` at `2A61`/`2B31`.
* `sound.c` — the FF75 requests fight.bin and town.bin produce are consumed, counted,
  (with `--sound`) logged with their names, and handed to `audio.c`.
* `opl2.c` / `opl2.h` — **a compact OPL2 (YM3812) synthesiser written for this port**
  (no third-party dependency): 9 two-operator voices with the register set the drivers
  use (`01` waveform-select enable, `20-35` AM/VIB/EG/KSR/MULT, `40-55` KSL/TL,
  `60-75` AR/DR, `80-95` SL/RR, `A0-A8`/`B0-B8` f-number/block/key-on, `BD` rhythm
  mode, `C0-C8` feedback/connection, `E0-F5` waveform), the four waveforms, the
  exponential attack and linear decay/release of the real envelope generator
  (rate `r` moves `(4+(r&3))/4 * 2^((r>>2)-13)` attenuation units per 49716 Hz
  sample, so `r`=48 decays 96 dB in 20.6 ms as the datasheet says), key-scale level
  and rate, feedback (π/16 … 4π), the two global LFOs and the five rhythm-mode
  drums.  It runs in floating point at the caller's sample rate, scaling every
  increment by 49716/rate.
* `msd.c` / `msd.h` — **the score interpreter**: `MSCADLIB.DRV` and `MSCSTD.DRV`
  ported line by line (hex tags in the file are addresses in those two drivers).
  Blob-B header, the 6 melodic tracks + the OPL rhythm track for AdLib and the three
  Tandy tracks for the speaker, note bytes (`dur<<4 | pitch`, rest, hold, legato,
  gate/staccato), all of `80-FF`, the loop/call/counter flow control, the `FF21`
  sync counters, the software vibrato, the OPL patch loader and level computation,
  the rhythm track's `BD` register handling and drum levels, the PC-speaker envelope
  and its two-voice output stage, `FF24` fade-out and the `INT 60h` calls the engines
  make (start / stop / pause / enable / the sfx channel claim).  **`MSD_JR`** is the
  Tandy / PCjr driver (`MSCJR.DRV`) down to the port-C0h bytes: the period and
  attenuation computation, the envelope generator, vibrato, the noise channel
  (`E9` / `EA`, the noise-on-key-on patches) and the shadow registers the claim /
  pause / enable services resend.  It can also emit an
  event log identical to `tools/msd2mid.py --dump`, which is what `test_audio.c`
  diffs against.
* `sn76496.c` / `sn76496.h` — the SN76496 core of the Tandy 1000 and PCjr: three
  10-bit tone dividers, the noise LFSR (N/512, N/1024, N/2048 or tone 2's rate;
  white and periodic; the TI 17-bit feedback of MAME's SN76496 and DOSBox-X's PCjr
  device by default, `SN_LFSR_NCR` for the Tandy 1000's NCR 8496), 4-bit attenuators
  in 2 dB steps.  It runs at the chip's own tick (clock/16 = 223.7 kHz for the
  3.579545 MHz clock) and box-filters down to the output rate.
* `sndjr.c` / `sndjr.h` — `SNDJR.DRV` in C: the two-voice effect driver for the Tandy
  chip (chip channels 2 and 1), ticked every `INT 8`, reading its tracks and 10-byte
  patches out of the original file, claiming chip channels from `MSCJR` with `INT 60h
  AX=5` and keeping its state across effects the way the original's data segment does.
* `audio.c` / `audio.h` — the back end: the 236.7 Hz `INT 8` clock derived from the
  sample counter (so the tempo is right whatever the frame rate is), the music driver
  on every second tick and the sound driver on every tick, exactly as STICK calls
  `[FF10]` then `[FF0C]`; the `9E53` request table that turns a level record's music
  index into a `ZELRES` resource; **the `SND*.DRV` effect driver** — a second small
  interpreter that reads its tracks, its 9-byte OPL patches and its duration tables
  straight out of `SNDADLIB.DRV` (or `SNDSTD.DRV`), arbitrates by the record's
  priority byte and claims OPL channels 4/5 from the music through `INT 60h AX=6`;
  a one-pole DC blocker (the half/abs-sine waveforms carry a large DC term the real
  card's output stage removes); the SDL2 audio callback; and the `--dump-audio` WAV
  writer.  Nothing here runs unless `main.c` opens it, so the test binaries and plain
  `--headless` stay silent and byte-for-byte deterministic.
* `render.c` — 320×200 VGA-index framebuffer, playfield 28×19 cells at (48,14), hero
  sprite in the three gfmcga passes, enemy/item sprites as 2×2 cells from `enpN.grp`,
  **projectiles and magic sprites as transparent tile-bank cells** (gfmcga 412F), the
  **walk-in cutscene**, and the **HUD**: the four `[2004]` gauge troughs (LIFE
  51,162 w33 · PLACE/ENEMY 51,174 w136 · GOLD 51,186 w66 · ALMAS 121,186 w66,
  row 0 black, rows 1-8 dark blue, row 9 the bright lip), the LIFE and ENEMY
  bars, the GOLD/ALMAS digits, the four `[200E]` narrow-font labels (their own
  records out of town.bin 6C93..6CB4 and fight.bin 6C44/6C4C/6C8F, green on a
  red shadow) and the `[2010]` place name — the cavern map's `[C00E]`, the town
  map's `[C004]` or, in a boss room, the boss's `[A002]+9` record, whose own y
  is 0xBB: the boss name replaces the GOLD line, as PLACE is replaced by ENEMY.
  All of that is compared pixel for pixel by `make verify`.  `town_render`
  draws the town: 28 × 8 cells at y 78, NPCs and the hero as 2×3 tman/mman sprites.
* `shell.c` / `shell.h` — **the two-engine shell**, lifted out of `main.c` so every
  front end takes the same code path.  It owns the map/tileset/AI-overlay/enemy-bank
  cache, `shell_enter_town` (7B79 / 99E0), `shell_enter_cavern` (town.bin 6FF8),
  `on_door` (7A83 → 7B32), the level record's bank loads (7EBB / 6117), the post-boss
  bank swap (7305) and the town frame with its cavern / town / shop / doorway
  actions (61FC).  `main.c` and `playthrough.c` are two front ends over it.
* `main.c` — SDL2 window, 4×speed-tick frame pacing, keyboard, headless PNG dump and
  the `--script` feeder; the two-mode loop itself is `shell_frame()`.  The window is
  resizable and `--fullscreen` starts full-screen (F11 / Alt+Enter toggles); the
  letterbox and the display filter are `present.c`'s job.
* `config.c` / `config.h` — **the player's settings file** (#42).  A small
  `key=value` ini at `SDL_GetPrefPath("awkto","zeliard")/zeliard.ini` (or, without
  SDL, `$XDG_CONFIG_HOME/zeliard/zeliard.ini`, `$HOME/.config/…`, or beside the
  binary) remembers the game folder, `--scale`, `--fullscreen`, `--video`,
  `--filter`, `--aspect` and the audio settings (`music`, `sfx`, `speaker`, and
  `volume` if present).  Every command-line flag overrides it for that run, and
  the in-game toggles (F3, F, F11, Z, F1/F2) are written back on exit.  A headless run
  (`--screenshot`, `--script`, `--trace`) takes only the game folder from it, so
  `make verify` cannot be moved by a developer's saved window settings.  The save
  is atomic (a sibling `.tmp` then `rename`).  `shell_find_dir` now resolves the game
  folder in the order `--dir`, the config's remembered folder, then the old
  `zeliard/` `../zeliard/` `./` probes, and only accepts a folder that really has
  `ZELRES1-3.SAR` (via `game_fopen`'s case-insensitive open); when none is found
  an SDL build shows a friendly first-run dialog naming the copyrighted files and
  where to put them, instead of only a stderr line.  `test_config.c` unit-tests
  the parser, the round trip and the atomic save.
* `present.c` / `present.h` — **the display filters** (#53): `--filter integer|sharp|
  smooth|scanlines|soft-scanlines|crt|crt-curved` (default `sharp`), F3 or V cycling them.  *integer* is the largest integer
  multiple of the source framebuffer that fits, nearest and centred; *sharp-bilinear*
  is an integer pre-scale of the source into an intermediate render target, then a
  linear pass to the 4:3 (or `--aspect 1:1`) display rectangle; *smooth* is plain
  linear; *crt* is sharp-bilinear plus a multiply overlay (an SDL_Texture in
  `SDL_BLENDMODE_MOD`, no OpenGL, so it runs on any SDL2 renderer, windowed or
  fullscreen, 4:3 or `--aspect 1:1`): a dark band on the seam between source
  scanlines (the `present_crt_row_gain` profile) and a faint R,G,B aperture-grille
  tint per output column (`present_crt_col_gain`), each switched off when a source
  pixel gets fewer than 3 output pixels.  The mask is rebuilt only when the content
  rectangle changes.  *scanlines* is sharp-bilinear plus only the band mask (grey, no
  grille); *soft-scanlines* is *smooth* plus the same bands; *crt-curved* renders the
  full *crt* picture flat into an offscreen target, then draws it through a 40x30
  `SDL_RenderGeometry` mesh whose vertices sit at barrel-mapped positions
  (`present_curve_map`, k = 0.14: edge midpoints stay on the border, corners are
  pulled in, the black beyond the bowed edge is the bezel) and a vignette texture on
  top (`present_vignette_alpha`).  `SDL_RenderGeometry` needs SDL 2.0.18+ (the web
  build's Emscripten SDL2 port is 2.28, the native droplet has 2.30); older headers
  compile crt-curved down to flat *crt*.  Aliases: `soft` = smooth, `curved` =
  crt-curved.  The choice is saved as `filter=` in the config.  Pure presentation — the framebuffer is untouched, so `make verify` (which
  renders through `video_to_rgb`) cannot see any of it.  The SDL-only half is
  exercised by `test_present` (SDL offscreen/dummy driver + software renderer), which
  is built and run separately from `make test`.
  **Zoom** (Z): `present_zoom_rect()` is the crop of the 320x200 layout -- the playfield (x 48..271,
  y 14..157) plus the HUD panel (y 158..195), 224x182 at (48,14); the stone frame (columns 0..47
  and 272..319, rows 0..13) and the blank panel margin (rows 196..199) are cropped away.  It scales
  with the source for the 640-wide modes.  `present_view()` returns the content rectangle of the
  cropped picture plus that source rectangle, shared by the renderer and the touch layout.  The
  playfield+HUD is nearly square (224x218 in display space), so in a 4:3 window it is pillarboxed:
  zoom removes the frame and enlarges the picture by about 10%, without ever cutting a playfield
  row or the HUD.  `test_present` checks the rectangle, the view and, through every filter, that no
  frame pixel reaches the window.
* `menu.c` / `menu.h`, `menu_sdl.c` / `menu_sdl.h`, `menufont.c` / `menufont.h` — **the in-game
  menu** (#139 step 1, [above](#the-in-game-menu-esc)): the page tree, navigation and layout in pure C
  (tested in `test_config.c`), the SDL drawing / keyboard / controller / mouse / finger half, and the
  lower-case bitmap font.  Bound to the port through a `MenuHost` in `main.c` whose setters are the hotkeys' own.
* `touch.c` / `touch.h` — **on-screen touch controls** (#54; restyled for #139 step 2),
  drawn by the port itself over the presented frame (after `present.c`, with SDL_Render
  primitives) so the same code serves desktop touchscreens, Android and mobile web.  The look
  and arrangement are the shipped Zeliard apps' (`TouchOverlayView.kt`, the wasm page): navy
  `#081020` panel, `#18304f` keys with `#2a3f63` edges, crimson / teal / gold / green round
  buttons, the menu font.  **Portrait** (the phone default): the picture at the top and an
  opaque panel below it with a strip of **Z 1-9 Y N** (Z = the zoom key, lit while zoomed;
  under **Modern UI** the strip is the speed's **− SPEED n +** instead, see below), a
  movement **stick** on the left (r = 0.17 of the width; left/right walk, up jumps, down
  kneels, the diagonals jump-walk or kneel-turn), round **SWORD** (crimson) and **MAGIC**
  (teal) on the right with **JUMP** (green, holds Up) and the gold **combo** (↕ SWORD: holds
  Up+Down and pulses the sword) above them (r = 0.09 of the width), and a bottom row of pills:
  **⚙** (the in-game menu, as Back), **ESC**, quick **SAVE** / **LOAD** (#52), **MAP** (the M
  viewer), **SPD** (the F9 speed dialog), **ENTER** (items) and **FF** (held: fast-forward).
  In a cavern SWORD is the auto-fire (S), as on the shipped apps: held it keeps swinging, with
  Down held it is the steady downward thrust.  **Landscape**: the same controls in the pillarbox
  columns beside the picture (strip and stick left, pills and buttons right) or over the
  picture when there is no room, drawn at `touch.opacity`.  The controls are drawn into a
  cached target texture, redrawn only when something they show changes, and blended in one
  copy.  Each finger is bound to the control it started on (SDL_FINGERDOWN/MOTION/UP), so
  thumbs are independent and a slide off a button does not release it; the stick's grab zone
  reaches past its ring, but a button it reaches over wins.  The result is direction bits,
  the sword/magic bits, the held menu bit and one-shot events, fed into the same paths the
  keyboard and controller use; the engine never sees the difference.  Every press on a
  control counts in `Touch.presses`, which main.c turns into a haptic tick (`platform.c`,
  `touch.haptics`, default on).
  `--touch auto|on|off`: *auto* (default) shows the overlay on the first touch (on Android
  from the start, unless a controller is connected) and hides it again when the keyboard or
  a controller is used, or a controller is plugged in (an OSD says so; a touch brings it
  back); `zeliard.ini` takes `touch.size` (percent, 50-200, default 100) and `touch.opacity`
  (percent, 10-100, default 50) and `touch.height` (`lowest`, `low`, `middle`, `high`, `highest`
  or the digit 0-4; default `middle`, #157) and `touch.pills` (`top` or `bottom`, default `top`, #160).
  **Modern UI** (#152; `modern_ui=0|1` in `zeliard.ini`, `--modern-ui` / `--no-modern-ui` /
  `--modern-ui=0|1`, Game → Modern UI in the menu; **on by default on Android**, off elsewhere):
  nothing in normal play needs a keyboard.  The strip loses Z, 1-9, Y and N and shows the game
  speed instead (#145): **−** (one F9 digit slower), the readout *SPEED n*, **+** (faster), live,
  with the new digit flashed on screen and kept as `speed=`; the SPD pill becomes **ZOOM** (Z's
  job, lit while zoomed); the menu's main page gets a Speed row.  The F9 dialog is never needed
  (the key still opens it).  What the old digits and Y / N did — they only ever typed into the
  original's own prompts — is kept by showing exactly those keys while a prompt reads them
  (`touch_set_keys`, main.c `touch_prompt_keys`): F7's *Sure?(Y/N)* gets two big **Y** and **N**
  keys, F9's *Select 0-9:* the digits 1-9, the sage's save name (`shop_text_entry`) one wide **NEW**
  key (#152 step 2: the next free HERO1..9); F7's *Input name:* is a picker that needs no keys, and
  a dialog that reads no keys shows an empty strip.  How each prompt answers the pad and touch is
  under *Modern UI and the prompts* above.  Modern UI off leaves the strip, the SPD pill and the
  menu exactly as before.
  **The modern look** (#154, `TST_MODERN`; whenever Modern UI or Modern controls is on, the
  classic overlay above when both are off).  Fewer, bigger controls, one job each.  Portrait: a
  slim system row right under the picture, **⚙** and **START** at the left (the menu, and the
  status / items screen that ENTER opened), **MAP**, **ZOOM** and **FF** at the right, kept up
  there out of the thumbs' way so they are not pressed by accident; the strip under it, empty in
  play (it shows Y / N, the digits or NEW only while the game prompts, and the − SPEED + strip only
  with *Speed buttons* on: speed is set in the menu); then, low in the panel where the thumbs rest
  and clear of the gesture bar, a big stick (r = 0.19 w, was 0.17) and the face buttons as an
  **Xbox diamond** (r = 0.095 w, was 0.09): **A** JUMP at the bottom, **X** ATTACK left, **Y**
  SWIPE top, **B** MAGIC right, each with its pad letter under the word, so the touch and the pad
  layouts are the same.  The colours stay the shipped apps' (crimson sword, teal magic, gold
  combo, green jump) rather than Xbox's, so the buttons keep their meaning for existing players.
  Landscape: ⚙ and START over the strip's grid and the stick in the left pillar, MAP, ZOOM and FF
  over the diamond in the right one; with no pillar room everything overlays the picture at the
  opacity setting.  ESC, ENTER, SAVE, LOAD and SPD are gone (where their jobs went: *Modern
  controls* above).  Under Modern controls JUMP is its own input (`touch_jump_held`, `TouchSample.jump`,
  latched like a tap, #143); under Modern UI alone it stays the original's Up.
  **Height** (#157, `touch.height`, Controls → **Height**): how high the stick and the face buttons
  sit, in five steps — **Lowest**, **Low**, **Middle** (the default), **High**, **Highest**
  (`touch_set_height`, `touch_layout_full`).  Portrait: Lowest is where #154 put the modern
  diamond, low in the panel and clear of the gesture bar; Highest is just under the strip; Middle
  is halfway, about 300 px higher than #154's on a 1080x2400 phone (on a 16:9 phone the panel is
  nearly full already, so the steps are small).  In the classic look Middle is the place it always
  had, Lowest just above the pill row.  Landscape (beside the picture): Lowest is the bottom of the
  pillars, as before; the stick and the buttons are lifted together, at most to just under the
  strip's grid (left) and the pills (right), Middle lifting them half of that.  Over the picture
  (no pillar room) the height does nothing.  Only the stick and the buttons move, never their size,
  the system row, the strip or the pills.
  **Buttons row** (#160, `touch.pills=top|bottom`, Controls → **Buttons row**; `touch_set_pills`,
  `touch_layout_pills`): where the modern look's system row (⚙, START, MAP, ZOOM, FF) sits.  **Top**
  (the default) is #154's place.  **Bottom**, portrait: the row at the foot of the screen, 0.045 w
  plus the pad above the bottom edge (clear of the Android gesture bar); the strip moves up right
  under the picture; the stick and the diamond re-flow between the strip and the row, their sizes
  capped to that room, Lowest just above the row and Highest just under the strip, so no Height
  level can reach the row.  Bottom, landscape (beside the picture): each column's pills go to its
  foot — ⚙ and START under the stick, MAP, ZOOM and FF under the diamond — the stick and the
  diamond stand on them and the strip's grid moves to the top of the left column; Height lifts the
  stick and the diamond from there as before.  Over the picture (no pillar room) and in the
  classic look (whose portrait pills are at the bottom already) the setting does nothing.
  The layout, hit-test, stick sectors and finger state are pure C (no SDL calls);
  `test_touch` unit-tests them (every control's hit, the strip / pill / cluster order,
  multi-finger independence, the stick zones and diagonals, the panel and pillar layouts at
  1080x2400 / 2400x1080 and smaller, and the tap latch of #143: the game reads the controls
  once a step, so a tap that starts and ends between two reads still counts once, while a hold
  reads exactly as before, and the Modern UI strip in its modes; #154's modern look at seven window
  sizes: the diamond and its hits, the system row, JUMP's own input and latch, START, the town and
  dialog labels, the classic layout back byte for byte when both toggles are off; #157's five heights in both
  looks at seven window sizes: inside the window, off the picture, nothing overlapping, each step
  higher, Highest under the strip, Lowest clear of the gesture bar, Middle the default; #160's pill row at
  the bottom at nine window sizes, four touch sizes and every height: inside the window, nothing overlapping, the row under
  the stick and the diamond and clear of the gesture bar, Top byte for byte the old layout, the classic
  look and the overlay untouched), built and run separately from `make test` like
  `test_present`.  `./test_touch --shot DIR frame.ppm` also renders the overlay over a game
  frame into `DIR/overlay_*.png` (the Modern UI strip into `DIR/modern_*.png`, and every height
  of both looks, portrait and landscape, into `DIR/height_*.png`, and the pill row at the top and
  the bottom at Low, Middle and High into `DIR/pills_*.png`) with the SDL
  dummy driver and a software renderer.
* `prompt.c` / `prompt.h` — Modern UI's answers to the keyboard prompts (#152 step 2, *Modern
  UI and the prompts* above): which `restore.c` / `speed.c` key a pad or touch input stands for,
  the F7 picker's opening row, the sage's default name and the bytes that type it, and the hint
  lines.  Pure C; main.c feeds it and draws the hint in the presentation layer.
* `platform.c` / `platform.h` — what the port asks of the phone (#139 step 2): a haptic tick
  and the orientation lock, through JNI into `ZeliardActivity` on Android, no-ops elsewhere
  (a desktop window is turned instead when the menu's Orientation row changes).
* `nav.c` / `nav.h` — **the autopilot** (not part of the original).  "Can Garland get
  from here to there" is a question about fight.bin's own rules, so rather than model
  them a second time the navigator *asks the engine*: every cell he can stand on is a
  node, and from each node a dozen short button macros are run on a throw-away clone
  of the real `Game` with the enemies switched off; wherever he settles becomes an
  edge tagged with the macro and its length.  The graph is executable by construction
  (MP10: 1542 nodes, 18190 edges, 197 k simulated frames, ~0.2 s).  Dijkstra from the
  goal over the reversed graph gives the field; playing is "run the macro on the
  cheapest outgoing edge, re-plan when he ends up somewhere else", plus the things a
  player does that the survey cannot see — back out of contact range, face what is
  hitting him, down-thrust whatever he is standing on, stand still and let the 719E
  regeneration run, and bump the cost of a patch of ground he cannot get out of.
  **Fixture rides.**  An elevator, a gate or a patrolling platform is a *moving*
  standable cell whose three cells live only in the ring, so every position one can
  reach is ground: `fixture_rows` / `fixture_cols` make a node of each of them
  (8024's "all three cells empty" rule bounds an elevator shaft), `probe_place_fixture`
  puts the fixture where the node needs it before the probe runs — under the hero's
  feet for a node it holds up, alongside for a ledge it passes, which is what a player
  does by waiting for it — and three extra macros ("ride 4", "ride 8", "sink 3") are
  probed from a node a fixture holds up, in *both* patrol directions, so "stand still
  and be carried" is a move.  Because the fixture's position is not part of the node,
  each such edge remembers the fixture and the column (or row) and direction it was
  probed at, and `edge_ready` refuses it until the live fixture is there: waiting on a
  ledge for the platform falls out of the ordinary planner, and `step_walks_off`
  refuses a bare left/right step whose destination has neither ground nor a fixture
  under it, so a stale plan cannot walk him off the end of one.  `test_playthrough`
  crosses both of MP10's floorless gaps with it (columns 1..15 at row 43 and 32..53 at
  row 53), and walks the whole Muralla-gate -> door-5 lap.
  **Three more things a player knows and the survey does not**, added while
  walking that lap.  *Lava costs*: the probe is immortal, so a node whose body
  cells touch one of the tileset's four hazard cells (7505/73C0) looks like any
  other; `build_field` now charges `NAV_HAZCOST` (48) to enter one, enough to
  walk round MP10's lava lake at columns 36-51 without forbidding a crossing that
  is sometimes the only way.  *Contact is broken with a real step*: 751F charges
  every frame an enemy is touching him, and the executor used to answer that by
  turning to face it and then stepping away, one frame each -- but 6824 spends
  the first frame of a move in the wrong facing just turning, so the two
  one-frame macros only flipped his facing to and fro while the enemy ate him (a
  full 800 LIFE gone beside MP10's (149,50) crawler).  Contact now gets a
  four-frame step away, before anything else.  *A jump onto a moving platform is
  never planned*: nine frames in the air is four to nine columns of platform, and
  the cell the survey measured is only where he lands if the platform is exactly
  where the probe had it; missing it off MP10's fix[2] drops him in the lava pit
  at (0..6, 44..47), which nothing climbs out of.  Jumping *off* a platform onto
  solid ground is still offered -- only the landing matters.  And an improving
  edge that has been dropped as unrepeatable is handed back when nothing else
  improves, because on a platform "it failed three times" is a statement about
  phase, not about the move.
  Two bugs came out of the same work: the edge chooser tested
  `dist[to] + cost < dist[here]`, which is *never* true where the anti-stuck penalty
  is still zero because that is exactly the equation `build_field` solved — so the
  navigator only moved at all once the "rooted to the spot" counter had poisoned the
  ground around it, and route 1 is 29 000 frames shorter now that it picks the field's
  own edge; and `fits` / `standable` rejected any row within three of the ring's wrap,
  so MP20's entry cell from Satono (row 62, feet on row 1) was not even a node and the
  whole map was unreachable.  Rows wrap with the ring now, and MP20's entrance half
  — which was not in the graph at all — is walked end to end.  (The claim that stood
  here, that the locked (171,54) is reachable from the Satono entry, was an artefact
  of the survey believing an elevator could be anywhere in its shaft; see "Where
  cavern 2 stops".)
* `playthrough.c` / `playthrough.h` — **the route driver**.  A route is a list of
  objectives ("walk to Muralla's weapon shop and buy a shield", "reach the door at
  map (128,32)", "kill the boss", "work this shelf until 500 EXP"); the *movement* is
  not scripted at all.  Shops are answered frame by frame: the driver pages the text
  with the select button and walks the cursor to the row the route names, using the
  `in_menu` / `menu_row` that `menu_select` now publishes.
* `test_physics.c` — 221 assertions (idle, walk, walls, jumps, ceilings, gaps, edge
  fall, ladders, conveyor, hazard, currents/updraft (2 per frame, and the frame still
  renders: #60), MP10 door/platform, elevators and the fixture-C
  patrol, locked doors + keys + the message-box lifetime, the C00C patch list, the
  26-frame walk-in, **and the ring/`[80]` alignment after scrolling both ways** —
  the last one walks MP10's entrance shelf 40 columns east and back and checks that
  ring column *i* is still map column `scroll_col + i` on every step, which is the
  regression guard for the `scroll_right` bug below; and #126 step 4's wider ring:
  the per-map E rule over all 31 system maps, and MP10 with a corridor carved through it
  walked all 240 columns east and back at E 0, 4 and 17, the ring equal to the map's
  `ring_fill` columns after every step, the hero on his pin 12 + E; step 5's door arches and
  moving platforms at both edges of a 70-column ring, and the cell animation over its view;
  #154's Modern controls switch (`Game.modern_jump`): Up in the open neither jumps nor carries a
  jump on, JUMP jumps and jump-walks exactly as Up did, Up+Down stays the combo, Up still mounts
  and climbs a ladder, MP10's door is entered by Up and jumped through by JUMP, and its elevator
  rides on Up; the jump field does nothing with the switch off).
* `test_combat.c` — 260 assertions: the eai1 tables, the damage formulas, contact (751F's
  4-column scan, the feet row under the middle two), the 63-frame death (98FC) and
  knockback, sword kills, EXP, drops, the bat wake window, the frog hop, **the eight
  projectile directions, the 31-shot cap, life/wall death, shot damage and the
  shield block; the cast state machine, the magic damage table, bolt speed, hit
  source `sel+1`, spell 7's screen-wide hit; the orb damage formula and hit source;
  the sound stub; every eai overlay's A008/A010 tables and a 200-frame run of each
  cavern's AI; the tall (2×4) spawn**; and #126 step 5's `wide ai`: every class of the eight
  overlays plays the same at E 0 and E 17 when it is the same distance from the hero, and acts
  in the wide ring's extra columns (dormant there at E 0); #158's SWIPE in the air (a fall with SWIPE held: under
  Modern controls the down-thrust holds on every airborne frame and starts once, then the combo's
  upward slash on landing; with the switch off the old combo pulse, which drops the thrust every
  other frame).  It also renders the DOSBox capture's scene
  for `make verify`.
* `test_boss.c` — 642 assertions: the `[A002]` block of **all eleven** boss
  overlays against docs/ENEMIES.md §3 (HP, EXP, gold, camera column, knock-left,
  start cell, contact damage, the name record); mp1d's level record (boss bit 7,
  AI 1 = CRAB, bank +5, post-boss banks +6/+7, an *empty* C010 list and no door);
  the encounter card's 12 frames; the crab's pose matrices and its 12 placed
  parts with their ring markers; the ×4 / ×8 damage rule against
  `damage_for_source`; the 40-frame death; EXP 120 + gold 150; the 72F1 pokes
  (the exit door lands on the hero's column, the reward object appears, the
  player-page flag is set); and a 200-frame run of TAKO, TORI, ZELA, ZEL2 and
  the four generic overlays with their marker and reward checks; and the layer
  tables of MEDA (21 + 8 + 6 parts) and LEGA (the nine pose popcounts against
  their byte-list run lengths) plus all four boss projectile templates; ZELA's
  column-major part order (A467) and vec 27's off-ring BL (96A1, #84); and the
  **part hit bit** — that an unstruck boss emits `hit = 0`, that the frame after a
  hit *every* part carries bit 5, that `sword_apply` then refuses them all so the
  boss takes no damage that frame, that the flag clears again the next frame and the
  blade lands, and that ZELA — one of the three overlays whose image has no
  `or byte [si+5],0x20` — never sets it while still taking the hit; and MAO2's
  phase-1 draws on the real MPA0 — exactly two `KRN_RANDOM` per teleport, the side
  from AL bit 0 (`A483`) and the throw/cast variant from AL bit 7 (`A3EC`) (#61).
* `test_shop.c` — 205 assertions: the font metrics and `format_number`; the
  STDPLY record and the page <-> Game mapping; the NAME.USR round trip (exactly
  256 bytes); **all nine rows of both the armour and the drug price tables**
  read out of the overlays and compared with docs/TOWN.md §7; the shield
  durabilities; buying the Wise man's sword in Muralla through the real menu
  widget (gold 5000 - 1500 + a 200 trade-in = 3700, `[92] = 2`, the old sword's
  stock bit set, `damage_for_source(1)` 1 -> 2); buying the Clay shield (50 G,
  30 durability, a shielded 40-point hit costing 40/4); a Ken'ko Potion into
  slot `[A6]`; the church heal (and that the "tired" script does *not* refill
  magic); a 30-gold night in Satono and the refusal at 10 gold; the bank's
  1:6 exchange, the amount entry (Left held clamps a deposit at the purse,
  `[88..8A]` = 150; a withdrawal of 150 - 10 - 1 = 139); the sage's "Record
  Experience" name entry (typed keys, Backspace, a cursor step, FF6C and the
  written NAME.USR); the sage's `EXP_NEXT`,
  cap and `LEVEL_TABLE` tables, `kenj_assess`'s four thresholds, the level-up
  (level 0 + 120 EXP -> level 1, 120/120 LIFE, 70 EXP left) and the one-level
  clamp; and the first-visit spell + `[E5]` bit (Yasmin teaches spell 1, Marid
  teaches none); and the phases `--fast-talk` paces by (#148): a church visit has
  boundaries while the printer runs, while a key is awaited (a page wait inside the
  printer counts as a key wait) and in the heal, and `in_text` / `in_input` are 0 after it.
* `test_town.c` — 176 assertions: the mrmp header, doors, cave record, exits, NPCs,
  walker range and dialogue; the mpat block list; the walk/scroll model and the block
  list; the door ±1 window; the edge exit; NPC markers, the type-1 walker's 2-frame
  cadence and the type-3 facing rule; Space dialogue in and out of range; the
  town → cavern hand-off landing on MP10 (61,7) with scroll (45,61); the return
  position (7DE1); the death penalties; and **the static screen art** — that
  mole.bin's four blocks cover exactly the left 48×200, the right 48×200, the
  224×13 strip and the 224×42 panel and never the playfield, that the panel is grey
  with white slot frames and carries `0x38C`'s cyan marks, that ympd paints y14..101
  with no far strip of its own and ckpd y30..101 with one, that every pair in a
  backdrop is one of the four colours the expander can make, and that encnt.grp
  composes "ENCOUNTER!" out of nothing but `[4FF5]` and `[4FF6]`.
* `test_status.c` — 93 assertions: the itemp.grp section layout (6 sword
  pictures of 270 bytes, whole numbers of 192-byte icons, the GMMCGA blank slot)
  and that the Training Sword picture actually paints; the three row lists
  packed out of the record (spells from `[BB..C1]`, key items from `[A1..A5]`
  with the leading "NO USE" slot, potions from `[A6..AA]`) and each cursor
  starting on the value in the record; that the potion row is offered outside
  town and not in it (A09E/A293); **all eight potion effects** — Ken'ko +80
  capped, Juu-en to full, Elixir only the selected spell (and nothing with none
  selected, but still consumed), Chikara all seven, the Magia Stone's four orb
  records (phases 0/4/8/12, ±1, 80 hits), the Holy Water table 80/90/100/110/
  115/120 capped at `[96]` (and nothing without a shield), Sabre Oil stacking
  `[E4]` and doubling / tripling `damage_for_source`, and the Kioku Feather's
  `menu_result = 8`; selecting a spell into `[9D]` and wearing an item into
  `[9E]` through the real cursor; the row change; the Enter debounce; and the
  window frames and header colours in the rendered framebuffer.
* `test_playthrough.c` — 207 assertions over two autopilot runs, two fixture
  crossings and a survey of cavern 1's topology (`make playthrough` prints the
  routes step by step):
  * **route 1, the opening**, played end to end with nobody at the keyboard: the
    castle, the King's 1000 gold, the road east into Muralla Town, the weapon shop
    (the Clay shield through the real menu widget), the cavern gate at column 205,
    ~130 000 frames of work on MP10's entrance shelf for 500 EXP, back out through
    the MURALLA door, two visits to the Sage (level 1, 120 LIFE), the church and back
    into the cavern.  Asserts the gold, the shield, the level, the LIFE and that both
    hand-offs happened.
  * **route 2, caverns 1-3, their bosses and their rewards**: MP1D/Cangrejo,
    MP2D/Pulpo and MP3D/Pollo, each fought to the 40-frame death and left through
    the exit door 72F1 puts on the hero's column, with Satono's smith and Sage and
    Bosque's smith in between.  **All three boss rooms are entered twice**, the
    way the maps mean them to be (see "What 72F1's third poke is for"): out onto
    the shelf, straight back in through the door standing beside him there, pick
    the boss's Key up off the floor of what is now an ordinary room, out again, and
    open the locked door the Key was for — MP10's (128,32) into Satono, MP20's
    (205,47) into MP30, MP31's (188,20).  **Cavern 2's whole descent is walked**:
    off Satono's *right* edge into MP20 at (6,62), the first of its two Keys at
    (89,44), the **locked (95,35)** that Key opens into MP21, a lap of MP21 that
    leaves by the ring's *column* wrap (see "How MP21 crosses"), back into
    MP20's row-36 corridor at (145,36), down the column-157 elevator to the second
    Key at (149,44), back up it, west across fix[7]'s gap at columns 113-122, down
    the column-108 ladder to the row-50 corridor, over fix[6] and the two elevators
    there and a jump onto the row-55 floor, and into MP2D through the room's own
    **locked** door at (171,54) — which is what MP20's header start record
    `(171,55)` says the way in is.  That leg alone is ~7,400 frames of unassisted
    walking.  **Cavern 3 is walked from the Hero's Crest**: four doors of the
    MP30/MP31 maze to MP30 (113,7), the crest tree at (166,54) broken open with
    the sword, three doors back out to Bosque, the smith, and then *west past the
    sentry* through his own column-7 door into MP31 (149,14) and the locked boss
    door at (188,20) — see "The sentry at Bosque's gate" below.  23 doors, five
    Keys, one Crest and three shops, all walked.  **There is no `P_GOTO` left**:
    26 doors, 16,691 frames, every leg walked by `nav.c` with the real physics
    and every locked door opened with a Key the route picked up.  Asserts three
    bosses, no deaths, the boss EXP and gold, three shops, fourteen doors, the
    Key left in the bag, the three boss-defeated story flags, that MP20's locked
    boss door was opened with a Key, and both doors a boss Key unlocked for good.
  * **cavern 1's topology**, surveyed three ways, because it is what the walking
    route depends on: from the Muralla gate at (61,7) the graph reaches 1073 of
    MP10's 1542 nodes and, of its six doors, only the MURALLA door back out and
    **(159,50) into MP21** — not the boss door and not the locked one; from where
    MP21's (15,50) door lands the hero, (95,50), the locked boss door at (26,15)
    *and* MP10's own Key item are both reachable; and from where Satono's left edge
    drops him the two doors on the boss shelf are.  It also pins the col-165 ladder,
    whose nodes exist only because the survey now hangs the hero on a ladder the way
    65C5 does.
  * **the fixture rides**: that the elevator shaft at column 48 is a node at every
    row 8024 lets the platform reach and not only at the row the record starts on,
    that the whole of fix[2]'s patrol (columns 1..15 at row 43) is standable while
    the map under it is not, that a mid-platform node really has ride edges and that
    they remember the fixture they need — and then two live crossings of MP10's
    floorless gaps with the planner driving, westward over fix[2] (67 frames) and
    over fix[3] at row 53 (638 frames — the platform has to come back for him
    now that the executor waits for it instead of walking off its front).
  * **the realtime save states (#52)**: `state_roundtrip_unit` round-trips a
    state blob in-process (the player record and the ring survive; a garbage,
    truncated or bit-flipped blob is refused; an E = 0 state is still version 1),
    `state_wide_unit` saves MP10 with a ring of E 4 (#126 step 4: version 2, E in
    the payload) and loads it into runs asking for E 0 and 4 (the saved geometry
    comes back, and 75 frames after it replay the saved run), `state_wide_relayout` re-lays an
    E 0 cavern (MP20) out for E 17 and back (#126, `docs/WIDESCREEN.md` 8.5: the hero keeps his
    cell, the old ring is the new one's middle as it was, the new columns' enemies are live at
    once, 0 -> 17 -> 0 is byte-identical) and loads an E 0 state into an E 17 run (live enemies
    outside the original ring for 60 frames, deterministic), and `statekeys_unit` pins the
    player-facing layer — the quick/slot file names, the request queue, and that
    a shop refuses a save and says so on screen.  The cross-run trace proof is
    `tools/harness/state_roundtrip.sh`, which now also drives the in-game
    request path (`--state-inject save:N load:N`, the same queue the keys use)
    and requires the whole trace to stay byte-identical.
* `test_audio.c` — 426 assertions over the sound back end:
  * **the score parser against `tools/msd2mid.py`**: all 17 scores in all three
    blob-B arrangements (AdLib, Tandy, PC speaker) are run through `msd.c`, and the
    decoded event stream — note on/off with velocity and the legato flag, drum hits,
    patch changes, CC7 volumes, the tick number of every one of them, and the tick at
    which the machine state first repeats (the song loop) — is diffed line for line
    against `python3 tools/msd2mid.py NAME --dump`.  All 51 match exactly; the test is
    skipped with a note if python3 or the tool is missing.
  * **the tick/tempo model**: `INT 8` = 236.7 Hz, the score rate
    `118.35 * (256-T)/256` for the tempo bytes docs/MUSIC.md quotes, µs/quarter =
    51,913,590/(256-T), and — driven through the real accumulator — exactly `256-T`
    score ticks per 256 driver ticks for every tempo from 0x20 to 0xA0.  mus1's loop
    is asserted at ticks 2305..5377 and mus5's body at 5664 ticks = 58.1 s, the
    cross-check docs/MUSIC.md makes against the MT-32 arrangement.
  * **the `9E53` music table**: the 14 `{archive, resource, name}` records the port
    compiles in are compared byte for byte with the table read out of `fight.bin`
    (`ZELRES2[0]` at `6000`), and every one of the 14 scores is loaded and run.
  * **`FF75` → the `SND*.DRV` effect table**: `SNDADLIB.DRV` defines 65 effects
    (7-byte records at `1743`: priority, two track pointers, the duration-table
    base); the priorities of the 15 ids the engines use are checked against the file,
    every track pointer is inside the track area or the empty stub at `201F`, every
    id the engines write to `FF75` resolves, and `SNDSTD.DRV`'s 5-byte records give
    the same 65 effects.  `INT 60h AX=6` is checked both ways: `CL` bits 0-1 mute the
    music's OPL channels 4 and 5, `CL = 0` gives them back.
  * **the OPL2 core**: a keyed-on voice at f-number 580 block 4 is rendered for a
    second and measured at 440 Hz by zero crossings, and key-off with RR 15 drops it
    a hundredfold inside 200 ms.
  * **note pitch**: every note-on in mus1's first 2400 ticks is compared with the
    f-number and block the driver programmes — all within 14 cents of the logged MIDI
    note (the game's f-number table is a uniformly flat scale), with the `E1` detunes
    accounted for separately.
  * **silence and determinism**: the engine hooks are no-ops while audio is off, and
    the same `--dump-audio` script rendered twice is bit-identical.
  * **the Tandy / PCjr back end (#34)**: the `sn76496.c` core (a 262 Hz tone from
    period 427 measured over one second of chip time, 2 dB attenuation steps, period 0
    = 1024, the four noise rates and the re-seed on a control write, periodic noise
    repeating, the NCR 8496 quirk, a rendered square wave), `MSCJR`'s `INT 60h`
    services at the byte level (AX=0 = `9F BF DF FF`, AX=5 claims, CL=0 resends the
    11 shadow bytes, pause / F1), every pitched tone write of the 14 scores against the
    event stream `msd2mid.py` already vouches for, and **the register-write stream
    itself**: `tools/jrtrace.py` runs the real `MSCJR.DRV` / `SNDJR.DRV` machine code
    under a CPU emulator (Unicorn) and hashes every byte written to port C0h with the
    `INT 8` tick it came on.  Eleven scripts (six scores from the first tick, effects over
    music, preemption, a score change mid-effect, AX=3 pause, F1, the `FF24` fade) and
    all 65 `SNDJR` effects on their own match those hashes.  When python3 with Unicorn
    is installed (`ZEL_PYTHON=...`) the oracle is also run live from the test.
  * **`--fast-talk`'s blips (#155)**: on all three back ends, eight effect-05 requests
    2 ticks apart in the one `FF75` slot run into one tone (AdLib, speaker), and the
    same eight through `audio_sfx_pace(2)`, handed over four at a time as a callback
    chunk sees them, come out as eight separate blips 2 ticks apart (measured on the
    rendered WAV, quarter-tick windows of the sample-to-sample difference).
* `test_config.c` — 367 assertions over the settings file (#42, the smooth modes #138 and #161's hybrid, the `touch=`, `touch.haptics` and `orientation` keys #139, `split_step` #143 (off / sprites / wipe, #161), `smooth_lock` #161, `fix_feather` #150, `fast_talk` #148, `speed` #145, `modern_ui` #152, `modern_controls` and `touch.speed_strip` #154, `touch.height` #157, `touch.pills` #160), the attack-shortcut pulse machine, where Modern controls' JUMP goes (`ctl_jump`, #154), SWIPE in the air (`swipe_air` / `hero_airborne`, #158) and the in-game menu's model, layout and font (#139: navigation, wrapping choices, sliders, disabled rows, the confirm page, the desktop and mobile rows and layouts, hit-testing; #160's split Save / Load state rows: Right onto the square and Left off it, Enter on either part, a dim square, the square's rect and hits in both layouts and orientations; #163's remembered place (Close vs Back, the page stack, row, square and scroll kept, forgotten after Resume / save / load / Restore / the Quit confirm, kept by the map, the L key's fresh legend, rows that changed meanwhile, a tap outside the panel) and the quick save's arm and confirm (empty slot: one press; arm, confirm, every way it disarms; quick load and the slot rows unguarded)): the sentinels
  `config_init` leaves, a full `key=value` parse, the lines it ignores (junk, a
  bare `=`, an unknown key, a bad boolean) and the whitespace/CRLF trimming, the
  `on`/`off`/`true`/`no` spellings, a lossless render+parse round trip, the atomic
  save (parent directory created, the `.tmp` gone, the file loading back, a missing
  file being no error), the XDG / `HOME` / next-to-the-binary default path and the
  `key.*` / `pad.*` binding lines (kept as text, last line wins, verbatim round trip,
  full-table refusal).
* `test_sync.c` — 144 assertions over the save-sync core and lifecycle (#55 steps 1-2) against an
  in-memory fake server (no libcurl, no network): key normalisation / generation /
  storage, the link record (including the Go client's own file), the pull/push
  decision and its refusal on an unlinked key, `NAME.USR` <-> `name.usr` mapping,
  the per-`.USR` newer-wins union with foreign entries (`save/1.sav`, `.jsdos/`,
  game files) copied byte for byte, extraction, the local backup, and the
  push / pull / `--force` / offline / token flows; and the in-game lifecycle: when
  it pulls, pushes, asks or stays off, the offline path, the Cancel path, the push
  coalescing and a real thread.
* `test_prompt.c` — 62 assertions over Modern UI's pad / touch answers to the keyboard prompts
  (#152 step 2, `prompt.c`).  F7 is driven through `restore.c` over a folder of `.usr` files: Y / N
  by OK / BACK, the picker opening on the player's file (scrolled into view), Up / Down carrying
  the name into the box, OK loading it, *Not Found* and back, *Re-Start*.  It also covers the F9
  digit picker through `speed.c`, the sage's default name (the first free HERO1..9) and the bytes
  that type it (replayed through kenjpro's box rules from four starting names), and the hint lines
  (set, short, drawable in the OSD font).
* `tools/compare_shot.py` — playfield diff against a DOSBox capture.


### Key and controller bindings (#42 step 2)

Every game action can be rebound in `zeliard.ini` with `key.<action> = <keys>` and
`pad.<action> = <buttons>` lines.  A value is a comma-separated list and **replaces**
that action's whole default set; leave the line out to keep the default.  With no
binding lines the port behaves exactly as before.  Unknown action or key/button names
are warned about on stderr and ignored (an action whose value has no valid name keeps
its default).  `config.c` keeps the lines as text and writes them back on exit
(SDL-free); `input.c` resolves them into the one table the event pump and the polled
movement read.

    key.sword = X, Left Ctrl, Right Ctrl
    key.quicksave = Ctrl+Period
    pad.magic = Y, B

Actions (default keys; controller defaults in brackets):

* `left` Left (d-pad left) · `right` Right (d-pad right) · `down` Down (d-pad down)
* `up` Up (d-pad up, A) — Z used to be a second jump key; it is the zoom key now
* `sword` Space, X (+ Left/Right Ctrl in the cavern) (X) — Space is the original's fire key · `magic` cavern C, Left/Right Alt;
  town the same
* `menu` Return, Keypad Enter: the status screen (Back; Start on the web) · `pause` Escape: the in-game menu (Start; Back on the web)
* `music` F1 · `sfx` F2 · `filter` F3 · `restore` F7, \ · `speed` F9, Backspace · `combo` A, held (Up+Down and a pulsing sword) · `autofire` S, held (a pulsing sword; held steady with Down) · `map` M · `fullscreen` F, F11 · `zoom` Z · `smooth` T · `wide` W · `legend` L (#149) · `screenshot` F12
* `turbo` Left/Right Shift, held (controller: right shoulder): fast-forward, see [Fast-forward](#fast-forward-turbo)
* `quicksave` Ctrl+. · `quickload` Ctrl+\ · `save1`..`save9` Ctrl+1..9 · `load1`..`load9` Alt+1..9
  (a `key.*` binding replaces both the cavern and the town default set)

Key names are SDL's scancode names (`SDL_GetScancodeFromName`): `A`..`Z`, `0`..`9`,
`Left`, `Right`, `Up`, `Down`, `Space`, `Return`, `Escape`, `Backspace`, `Tab`,
`Left Ctrl`, `Right Alt`, `Keypad Enter`, `F1`..`F12`, `Period`, `Comma`, `\`, and so
on.  A hotkey (one-shot) binding may carry a modifier prefix: `Ctrl+`, `Alt+`,
`Shift+`, `Gui+` (e.g. `Ctrl+Period`); movement/button bindings are polled, so a
prefix there is ignored.  Controller buttons use SDL's names: `a b x y back guide
start leftstick rightstick leftshoulder rightshoulder dpup dpdown dpleft dpright`.
Only the pad's `up/down/left/right/sword/magic/menu/pause` actions are used; the left
stick stays a fixed direction input.  Alt+Enter (fullscreen) and Q (quit while paused)
are not rebindable.

Verification: `make verify` renders nine positions headlessly and compares them with
the DOSBox captures.  All 53 checks are 100 % pixel-identical, three of them over
the **whole 320×200 screen** — every pixel of the frame, the backdrop, the
playfield and the HUD at once:

| check | region | match |
|---|---|---|
| start position vs `cavern.png` | 224×144 playfield | 100 % |
| HUD LIFE bar / GOLD / ALMAS vs `cavern.png` | (84,163) 100×6, (76,187) 36×8, (152,187) 30×8 | 100 % |
| frog sprite vs `cavern_enemy.png` | (128,102) 16×16 | 100 % |
| ceiling creature vs `cavern_enemy.png` | (192,14) 16×8 (lower half) | 100 % |
| whole `cavern_enemy.png` playfield | 224×144, hero masked | 100 % |
| town tiles vs `town.png`, screen cols 0-3 / 7-9 / 12-25 | map rows 3-7 (y 102..141) | 100 % |
| town hero sprite vs `town.png` | (256,118) 16×24 | 100 % |
| armour shop portrait / text box / menu vs `shop_armour.png` | (56,23) 96×52, (52,96) 216×55, (164,29) 96×55 | 100 % |
| **status screen vs `menu.png`** | the whole 224×144 playfield | 100 % |
| **status INVENTORY window vs `menu.png`** | (180,63) 92×94 | 100 % |
| **MP10 vs `cavern.png`** | the **whole screen** 320×200 | 100 % |
| **Muralla vs `town.png`** | the **whole screen** (ympd + parallax at `scroll_col` 179) | 100 % |
| **the status screen vs `menu.png`** | the **whole screen** | 100 % |
| mole.bin's stone frame vs `boss_cangrejo.png` / `shop_armour.png` | (0,0) 48×200, (272,0) 48×200 | 100 % |
| the strip above the playfield vs `cavern2.png` | (48,0) 224×14 | 100 % |
| the HUD panel vs `restore_menu.png` | (48,158) 224×42 | 100 % |
| the ckpd cave backdrop vs `town_satono.png` | (48,30) 224×48 | 100 % |
| the ckpd far parallax strip vs `town_satono.png` | (48,14) 224×16 | 100 % |
| the near ground strips vs `town_satono.png` / `town.png` | (48,142) 224×16 | 100 % |

A view shifted by 3 columns scores 83 %, so the comparison is sensitive.  The
`cavern_enemy.png` scene is reproduced by putting the hero's top-left at map
(69, 7) of MP10 (scroll 53/61), a class-2 frog facing **left** in sit frame 1 with
its top-left at map (67, 8), and the second creature at ring column 22 one row
above the window.  The `town.png` scene is Muralla Town with `scroll_col` 179
(the right end of the 215-column map), Garland on map column 209 in walk frame 3
facing right.

**Doc corrections found so far**

1. `docs/ENEMIES.md` §2 and `docs/DOSBOX_RECIPE.md` §6/§8 call the second creature in
   `cavern_enemy.png` a "salmon/red ceiling blob" / bat; its cells are enp1 79/80,
   i.e. the **class-1 snail**, frame 0, facing left (128/128 pixels match).
2. `docs/FIGHT.md` §7 says the AI overlay is `ZELRES3[request+1]` and the enemy bank
   `ENP1..ENP8` by index; both request tables (9CBC and 9D8D) actually **interleave**
   the cavern and boss entries — 0 EAI1, 1 CRAB, 2 EAI2, 3 TAKO, 4 EAI3 … 14 EAI8,
   15 AKMA, 16 MAO1, 17 MAO2, 18 ZEL2 — and the resource numbers are 2, 10, 3, 11, 4,
   12, 5, 13, 6, 14, 7, 15/16… (`AI_RES`/`ENP_RES` in `enemy.c`/`gfx.c` hold the exact
   lists).  Only the cavern-1 case works with "+1", which is why the first version of
   this port looked right.
3. `docs/FIGHT.md` §6 "Regeneration" says the death penalty is "gold halved";
   `docs/TOWN.md` §10 corrects the register names, and 99AD really clears the 24-bit
   GOLD `[85..87]` and halves ALMAS `[8B]`.  FIGHT.md should say so too.
4. `docs/FIGHT.md` §5 says the hero is pulled back toward screen column 12 in towns
   as well; town.bin's free zone is screen columns **0x0B..0x10**, and walking left
   settles him on 0x0A (67BF tests `>= 0x0B` *before* decrementing).
5. `docs/TOWN.md` §3 says the C00B cave list has "no terminator" but does not say how
   its length is found; the port sizes it from the largest cave index used by the door
   and exit records (the same rule `tools/mdt2png.py` uses).
6. `docs/ENEMIES.md` §1 and `src/ai/ai_common.h` describe `[A002]+9` as pointing at
   `{u8 x, u16 y, u8 len, chars}`.  It is an ordinary video `[2010]` **positioned
   label**, `{u8 x4, u8 y, u8 xoff_px, u8 len, chars}` (docs/VIDEO_DRIVERS.md §1.1):
   MEDA, LEGA, AKMA, MAO1 and MAO2 all have 2 in the third byte, which under the
   documented reading would put the name at y = 0x02BB.
7. `src/ai/boss_tori.c` (and docs/ENEMIES.md §3 "Pollo") has the two Pollo tables the
   wrong way round: **`[A6CB + 2n]` is the 9-byte column bitmap and `[A64D + 2n]` the
   `{type<<4 | frame}` byte list**, not the reverse.  Proof: the popcount of every
   A6CB entry equals the length of the matching A64D run exactly (2,2,3,2,2,2,2,2,2,2,
   3,3,3,10,9,9,10,10,10, summing to the 88 bytes between A673 and A6CB), while the
   other way round the "bitmaps" overlap each other 2-3 bytes apart.
8. `src/fight.c`'s comment on `72F1` says the exit door is put at
   `scroll_col + hero_col` "(+9 when the poke list's last byte != 0)".  `7373` tests
   the **ring cell five columns to the left of the hero** (`test byte [si-5]` with
   SI from `6DB1`), not the poke list.  mp1d's poke list also ends with a
   `{0x0000, 0xFFFF}` pair *before* the 0xFFFF terminator, i.e. it writes 0xFFFF into
   the player record at `[00]/[01]`.
9. `docs/TOWN.md` §7's armour and drug price tables are indexed by `[C006] - 1`, and
   **cmap and mrmp share `[C006] = 1`** (verified in all ten town maps).  The printed
   row labels are therefore one town out from "Muralla" on: row 0 serves the castle
   *and* Muralla, row 1 Satono, ... row 8 Esco.  In play that means the Training sword
   costs **400** in Muralla (not 800) and Esco uses the row the table calls "Pureza".
   The values themselves are all correct.
10. `docs/VIDEO_DRIVERS.md` §1.1's player-record list mislabels four fields:
   `[0x93]` is the equipped **shield** and `[0x94]`/`[0x96]` its HP and max HP
   (armrpro A686/A6A6/A6B7), while `[0x9D]` is the selected **magic** and
   `[0xAB..0xB1]` / `[0xB4..0xBA]` the magic charges and their maxima
   (kenjpro A965/A325, churpro A0CB).  `port/physics.h` already used the right names.
11. `src/shops.c` glosses gtmcga `GT_DRAW_CELL`'s BH as a 4-px unit ("x4 0x0E = 56 px").
   It is a **cell** column (8 px): the armour shop's portrait table says "x4 7" and
   `docs/screenshots/shop_armour.png` puts that portrait's yellow frame at exactly
   x = 56 = 7 x 8, spanning 12 x 8 cells.  With the 4-px reading the portrait lands
   28 px too far left (the port scored 31 % there before the fix, 100 % after).
12. `src/ai/boss_zela.c` and `docs/ENEMIES.md` §3 (Agar) give the right-hand bolt as
   cell **0x12**; the 13-byte template at A55F says **0x14** (the left one at A552 is
   0x15 as documented).  ZEL2's pair (A543/A550, cells 05/04, damage 120) is right.
13. `src/ai/boss_meda.c` and `docs/ENEMIES.md` §3 (Vista) give the drip as "cell 0x32,
   50 cells"; in the template at A6E0 the **cell is 0x30** and 0x32 *is* the 50-cell
   life byte.  The port now reads all four boss projectile templates straight out of
   the images (`boss_shot_template`) so this class of slip cannot recur.
15. **`src/fight.c`'s item-state table is indexed by `type & 0x1F` directly**, not by
   `(type & 0x1F) - 0x10`: 8E14's own list is 0x10 **sword-breakable**, 0x11
   **touch-breakable**, 0x12 flash, 0x13 treasure box, 0x14/0x15 coins (1/10 gold),
   **0x16 Key**, **0x17 lion's-head Key**, 0x18 +80 HP, 0x19 full recovery, 0x1A the
   cavern's key item, **0x1B a 100-gold coin**, 0x1C a chest with a message, **0x1D
   the Hero's Crest**, 0x1E key item 1.  The port had the whole tail shifted by one
   from 0x16 on, which made every Key in the game a 100-gold coin — including the
   boss reward (`type 0x76`) that unlocks the door out of cavern 1 — and then had
   0x10, 0x1B, 0x1D and 0x1E wrong for four more sprints; both fixed in `enemy.c`,
   and the table is quoted byte for byte under "Doc corrections" below.
16. `item_state_0x13`'s treasure box selects its prize with **`phase & 0xF`**, not
   `phase >> 4`; the shipped boxes carry 0..3 in the low nibble (MP10 (26,23) is a
   100-gold box, (99,31) a 50-gold one), so with the old reading every box in the game
   paid 50 gold.
17. **7B25 was missing from the port's `door_check`**: passing through an *unlocked*
   door ORs `d->flag_mask` into `*d->flag_ptr` (`src/fight.c` 1457).  That is how the
   post-boss exit door records that cavern 1 has been cleared (`[03] |= 0x20`), and
   the C00C patch lists key off exactly those bytes.
18. **914C's event-object flag was stubbed out**: an object with `+7 bit5` keeps a
   `{flag byte, mask}` pair in `+B`/`+D` instead of a respawn column, and removing it
   ORs the mask into the player page.  MP10's four event objects set `[02] bits
   80/40/20/10`, MP20's seven set `[0A]`/`[0B]`, and the boss-room reward chests set
   `[02] |= 08` / `[0B] |= 10` / `[13] |= 04` — which is what stops them coming back.
19. MP10's boss corridor (rows 32-35, columns 122-152, with the doors to MP1D at
   column 141 and to Satono at 128) is sealed on the left by the block at 119-122 and
   on the right by a **conveyor staircase pushing right** (columns 153-156): `walk_left`
   refuses to move while `conveyor == 1` (663E), and `gravity` skips `conveyor_check`
   while `vstate & 0x80`, so the only way *in* is fight.bin's own door at (26,15) — a
   locked door — or the exit door 72F1 creates.  Worth a line in `docs/FIGHT.md` §5:
   it is not obvious from the map that the corridor is one-way.
20. `src/town.c`'s gloss on `font_advance` ("space 5, `I` 3, `W`/`M` 8") is one entry
   out: the 3 belongs to `\` (which prints as an apostrophe); `I` advances 5.  The
   table itself is verbatim and drives a text box that is pixel-identical to the
   DOSBox capture.
21. `src/ai/boss_akma.c` calls Alguien's face patch "1 column x 2 rows"; A570 writes
   the second byte at `di + 0x10`, i.e. the **next column**, so it is 2 columns x 1
   row.  (The wing-tip patch, which uses `di + 0x0E` after two `movsb`, really is
   5 columns x 2 rows.)
22. `src/ai/boss_mao1.c` and `docs/ENEMIES.md` §3 say Jashiin's poses 0..2 "use class
   0 only".  Pose 2's byte list (`[A4BA]`) starts `18 16 17`, i.e. **class 1** — only
   poses 0 and 1 are the pure class-0 human figure.
23. Not a correction but a gap worth recording: a boss's `[A002]+9` name record has
   y = **0xBB** in all eleven overlays, which is the GOLD row, and `6150` draws it
   through `[2010]` while `6C55`/`6C87` put ENEMY where PLACE goes.  So in a boss
   room the HUD reads `LIFE / ENEMY <bar> / <boss name> ALMAS` — there is no GOLD
   line at all.  The DOSBox capture `boss_cangrejo.png` confirms it.
24. `docs/ARCHITECTURE.md`'s overlay-slot table (row **B**) lists `mole.bin` among
   the overlays loaded to `BASE:A000`.  It is not: GAME.BIN `A16C..A18D` loads it to
   **`(BASE+0x3000):0000`** (the segment goes into the far pointer at `A472`, whose
   offset word at `A470` is 0) and `call far [0xa470]`s it once, with the video mode
   in `AL`.  Nothing else ever touches it, and what it draws — the stone frame, the
   strip above the playfield and the grey HUD panel with its item-slot frames — is
   why neither engine has any code for them.  Worth a line in ARCHITECTURE.md and
   in docs/VIDEO_DRIVERS.md; the port's `gfx_load_screen_frame` is the reader.
25. `docs/TOWN.md` §4.3's screen table splits y 14..29 ("far backdrop strip") from
   y 30..77 ("backdrop painted by ympd/ckpd, static").  That is the **underground**
   layout: `ckpd.bin` really does paint the two separately (224×72 at (48,30) and a
   112×16 strip at (48,14) that is duplicated to (160,14) and is the one
   `GT_SCROLL_FAR_*` moves).  Above ground `ympd.bin` paints **one 224×88 picture
   at (48,14)**, so rows 14..29 there are part of the panorama and never scroll.
   Both also paint **to y 101**, not to y 77: rows 78..101 are the strip
   `GT_CAPTURE_BACKDROP` grabs and rows 0-2 of the map then show through their sky
   mask, which is why the table's "78..141 the 8 map rows" and "rows 0-2 show the
   strip captured from y 78..101" are two views of the same pixels.
26. `docs/TOWN.md` §4.3 does not say how far the near strips are shifted per step
   beyond "8 / 16 px".  The phase is `scroll_col × 8` and `scroll_col × 16` modulo
   the strips' own 112-px width: `town.png` was captured at `scroll_col` 179 and its
   two strips are exactly 88 px and 64 px along, which is what `make verify` now
   pins.  The far strip's step is 4 px on the same 112-px cycle.
27. `docs/ENEMIES.md` §"A030/A070" is right that the hit flash is skipped in boss
   maps — gfmcga `3713` tests `[FF34]` *before* the `add al,3` — but that leaves
   `hit |= 0x20` looking useless in a boss room, and it is not: eight of the eleven
   overlays write it into every part they emit while their own hit variable is set,
   and `sword_apply` (6F8B) refuses a marker whose object already has bit 5.  Its
   whole effect there is to halve how often the blade can land.  Worth a sentence
   in §1 next to the part-buffer rebuild.

**A port bug worth calling out** (found while porting MAO2, fixed in `shell.c`):
`shell_load_enemy_banks` took the level record's `+5` bank whenever the map's AI
index was a boss overlay.  For the ten `mpNd` rooms that is right — their `+4` is
0xFF — but **mpa0's `+4` is 17 (MAO2.GRP) and its `+5` is 0xFF**, so the final
boss map ended up with *no* sprite bank ("cannot load enemy bank 255") and
Jashiin was invisible, under the generic overlay as much as under the new one.
6117 copies `+5` over `+4` unconditionally; when `+5` is 0xFF that request
simply fails and leaves whatever 7EBB already loaded in place.  The rule is now
"`+4` unless it is 0xFF, then `+5`", which is what all eleven maps want, and
`test_boss.c`'s `boss banks` case pins every one of them.

## Save sync (`--sync`, #55 steps 1-2)

The town saves (`NAME.usr`) can be exchanged with a `zeliard-wasm` save server, the
same one the web build and the desktop launcher use, so a save made in one place
loads in another.  The design, the wire protocol and the plan are in
[`docs/SYNC.md`](../docs/SYNC.md).  Step 1 is the command-line tool below; step 2
(further down) hooks it into play.

```
zeliard --sync status                       # key, link state, both sides' timestamps, what pull/push would do
zeliard --sync pull  [--force]              # server -> game folder
zeliard --sync push  [--force]              # game folder -> server
        --sync-key ABCD-EFGH                # use (and remember in <config dir>/sync-key) this key
        --sync-base https://host/           # the server, else sync_base in zeliard.ini
```

Each run does its job and exits, and never rewrites `zeliard.ini`.  The `sync`,
`sync_base`, `sync_key` and `sync_token` keys are read from it; the link record
(`sync-links.json`, the Go client's schema), the key file and `backups/` live
next to it.  A first key is generated in the web app's 4-letter format.

* A key this device has never synced with, that already holds a save, is **never**
  resolved automatically: both directions refuse (exit 3) and say how to choose,
  `--sync pull --force` (take the server; local `.usr` files are zipped to
  `backups/` first) or `--sync push --force` (keep this device).
* Only the `.usr` files are managed, per save, newer wins (2 s slack).  Every other
  entry in the server's bundle (`save/1.sav`, `.jsdos/`, the game files) is carried
  through a push byte for byte.  The port cannot build a bootable bundle, so a push
  needs one on the server already (save once in the web app with the key).
* Needs libcurl at build time (found with `pkg-config`, like SDL).  Without it the
  binary builds and `--sync` reports "built without network support".  The zip code
  is the vendored [miniz](third_party/miniz/LICENSE) (MIT).
* `tools/sync_roundtrip.sh` runs the whole thing against a local copy of
  `saves-api.py` (never the live server).

### While playing (step 2)

With `sync = on` in `zeliard.ini` (and a `sync_base`; the key comes from `sync_key`
or the remembered key file) an **interactive** run syncs by itself:

* **Start:** the server's save is pulled before the game folder is read (newer
  wins, the same rules as `--sync pull`).
* **Ask before linking:** if this key was never synced here and the server already
  holds a save, and this folder has saves of its own, nothing is touched. A modal
  (the F7 dialog's window and text) opens before the town loads, with the web app's
  two choices: *Keep cloud save* (= `pull --force`, local saves backed up first) or
  *Keep this device's save* (= `push --force`).  Up/Down and Enter choose; Esc, or
  closing the window, turns sync off for the session and changes nothing.  If this
  folder has no saves the server's is taken without asking (as the web app does).
* **Save:** each Sage save (`player_save_usr`) queues a push on a background thread
  (SDL thread; the frame loop never waits, several saves in a row coalesce into one
  push).  The port writes a `.usr` rarely, so this replaces the Go client's 2-minute
  timer.
* **Exit:** waits for a push in flight, then pushes once more if a save has not
  gone up yet (offline earlier, say).
* **Offline:** logged in one `[sync]` line and skipped; play is never blocked: the
  connect timeout is 3 s (10 s for the whole start-up pull, 20 s for a push).  The
  next save, or exit, tries again.  A wrong token or other hard error switches sync
  off for the session.

`--script`, `--trace`, `--save`, `--screenshot`, `--headless`, `--pilot`, the
`--state-*` tool flags and the differential harness never sync and never show the
dialog (`synclife_begin` is not even asked), so scenario traces are unchanged.
The engine is untouched: the only hook is `player_usr_saved_hook` in `player.c`.
Code: `synclife.c` (the decisions, SDL-free, unit-tested in `test_sync.c`),
`syncdlg.c` (the dialog), glue in `main.c`.  The start-up pull, the
dialog and the offline path are also driven against a local `saves-api.py` by
`tools/sync_roundtrip.sh` (SDL's dummy video driver).

## Stubbed / not yet implemented

* **Boss overlays: all eleven are ported.**  Vista's tentacle-pose *index* and
  Tarso's face-patch slot are the only inferred pieces; everything else — every
  layer table, pose list, column bitmap, path, script and string — is read out
  of the overlay image at run time.  The four that were on `boss_generic.c`
  (DRGN, AKMA, MAO1, MAO2) were written against `ndisasm` listings of the
  images, because the Ghidra output for three of them is unusable; the compose
  routines (DRGN A758, AKMA A7CC, MAO1 A2D3, MAO2 A939) and the record
  emitters were read instruction by instruction, which is where the AKMA face
  patch ("2 columns × 1 row", not the other way round) and MAO1's pose-2 class
  came from.  Only the *animation* is now unverified against the original —
  there is DOSBox ground truth for Cangrejo and (new this milestone) for
  **Paguro**, cavern 7's boss, whose room MP73 is straight through Llama Town's
  column-222 door; the other nine boss rooms still have no town door.
* **The per-boss idle animation hooks** are still skipped (the `[E6]` boss-room
  walk-in is in — see "Corrections found while walking cavern 1").  The part hit bit **is** written now: eight of
  the eleven overlays carry `or byte [si+5],0x20` in their part emitter (CRAB
  `A6BC`, TAKO `A44D`, TORI `A510`, MEDA `A4F5`, LEGA `A501`, DRGN `A644`, AKMA
  `A5D1`, MAO2 `A763`), gated on the overlay's own hit variable, and ZELA, ZEL2
  and MAO1 have no such write.  It is **not** a flash: gfmcga `3713` tests
  `[FF34]` before the palette bump, so nothing flashes in a boss room at all.
  What it does is throttle the blade — `sword_apply` (6F8B) skips a marker whose
  object already has bit 5 — so a boss can be struck at most every other frame,
  which is half the damage the port used to do.
* **The encounter card is in** — `encnt.grp` decoded through gfmcga's own 28x5
  cell map, "ENCOUNTER!" in the two reds on black, flashing twelve half-frames
  starting with the card up (60BC draws it before the loop).  The `[E6]` boss-room
  walk-in (61A8, only mp90 uses it) runs now, including 61DB's hand-off to MPA0.
  (The *shop* `[A002]` hooks are a different thing and are all in; the per-boss
  idle animations still are not.)
* **Shop details.**  The bank's amount entry is simplified to "deposit/withdraw
  everything" (the original's 24-bit Up/Down/Left/Right entry is not ported) and the
  sage's name-entry dialog and `*.usr` file browser are replaced by `--name`.  The
  **shopkeepers' idle animations are in** — all seven `[A002]` hooks, checked
  against DOSBox frame by frame (see "The shopkeepers' [A002] idle hooks").
  omoypro (the Princess' chamber, the ending hand-off) is loaded but only draws
  its picture, which is what the original does too: its `[A002]` word is `A004`,
  the bare `ret` byte in front of its entry point.
* **The dialogue box's yes/no widget** (`74D3`) now runs for both opcodes: `81`
  (the bsmp sentry: Yes → script 12, No → 13) and `89` (llmp's Asbestos cape:
  declined → 6, under 2500 almas → 7, otherwise `[8B] -= 2500`, `[34] |= 0x40`,
  item 5 into `[A1..]`, patches re-applied, script 8).  Only the *geometry* of the
  two boxes is inferred — `6655`/`66AD` build `BX` out of the dialogue box's own
  position with an addend the listing does not disambiguate, so the port places the
  menu beside the box; everything the widget does is the original's.
* **The status screen's hidden LEVEL/EXP panel** is bound to the exact key chord
  `[FF18] == 0x0286` in the original (docs/TOWN.md §12.3).  The port has no
  key-mask model, so it is reachable only through the `K` script token / a third
  button bit.
* **The town backdrop is in** (ympd.bin / ckpd.bin and all three parallax strips,
  see `town.c` above); what is still approximate is the *phase* of the strips, which
  the port derives from `scroll_col` rather than keeping the original's running
  `FF2A` counter — the same value in every situation the captures cover, but a
  restore into a scrolled town would leave the original at phase 0.  The dialogue box
  scrolls by whole lines where the original slides the box up ten single pixels.
* **Magic sprite artwork.**  The spell shapes, motion, timing and damage are the
  originals, but the 24 cells the sprites use (bank slots 0x67..0x7E) are refilled per
  spell by gfmcga 44CE from a table in the *parked* segment, which the port does not
  load; it draws the cavern tile bank's own cells at those slots instead.
* Item state 0x1C (`903C`, a chest that prints a line) latches and animates but
  says nothing: its text comes from a per-map table at `[C017]` that is not decoded.
  0x1A and 0x1E put their key item in `[A1..A5]` the way `90B8` does *and* set the
  boots `[9E]` directly, where the original leaves the wearing to the status screen.
  The treasure-box gold table is implemented but its `phase` encoding is unverified,
  and the pickup latch is simplified to "collect on overlap".
* The swing length is a 6-frame approximation: the original's `attack_var` is
  driven by gfmcga 3E45, which has not been decoded.
* HUD: the gauge troughs, the LIFE/ENEMY bars, the GOLD/ALMAS digits, the
  narrow-font labels, the place name, the grey panel, the stone frame and the
  item-slot frames are all pixel-exact now — `make verify` diffs the whole
  320x200 screen against three of the captures.  The row of **Tear slots**
  GAME.BIN's `A3A5` draws along the top border through `[203E]` when `[A0]` is
  non-zero is in now (`tear_draw_slots`); no capture shows it, because a fresh
  player has no Tears, so it is covered by `test_cutscene` instead.  The sign
  text is not drawn.
* Music: the MT-32 back end (`MSCMT.DRV`, blob A) is not implemented — `msd.c`
  parses the arrangement but only OPL2, the speaker and the Tandy / PCjr SN76496
  (`--tandy`, #34) are synthesised.  The `SNDADLIB` / `SNDJR` proximity/ambient routine
  (`15A3` / `1656`, the `FF08` entrance-distance sound) is not ported, and neither is the Esc pause box, so
  `INT 60h AX=3` has no caller in the port.  The one game-driven fade is the boss
  death (`FF24 = 0x0A`); a music change at a door restarts the score instead of
  fading it.
* Hit-flash palettes, the hero death animation and the "doorway to the past".
  (The Roka demo — the Tear cutscene — is in; see `tear.c`.)
* Three of gdmcga's slots are approximations rather than ports, because they are
  only used as scene transitions and nothing in `docs/screenshots/` shows one
  mid-flight: `gd_wipe` (3E8B) does not stamp the two picture-box borders into
  the source bitmap first (3FEF), and `gd_end_open` / `gd_end_close`
  (4080/4162) reproduce the width profile and the 57-step converging aperture
  but not the exact `stosb` tail of the 23..27 row band.  `gd_fx_sand` (38E6)
  *is* a full port, tables and all.  The five non-MCGA gd builds
  (`gdega/gdcga/gdhgc/gdtga`) are not read, as for the video drivers.
* EGA/CGA/Tandy render modes (only the MCGA pair-packing path).

## Sound

`--dir`'s `MSCADLIB.DRV` is **not** loaded: the driver is ported, not run.  What is
read from the game directory is the data — the `.msd` scores out of `ZELRES1-3.SAR`
and, for the effects, `SNDADLIB.DRV` / `SNDSTD.DRV` themselves, because the effect
tracks, their OPL patches and their duration tables live inside those files.

**What plays.**  A cavern's score is the one its level record names: byte +0 bits 1-4
index fight.bin's `9E53` request table (`mgt1 ugm1 mgt2 ugm2 mus1..mus8 mbos mmao`),
and the ten town maps use the same field, so Muralla plays `mgt1`, the caverns play
`mus1..mus8`, the boss rooms `mbos`.  A cavern entry takes three steps, as in the original
(docs/MUSIC.md "Cavern entry"): `7E93` compares the index with `[C8]` and, if it changed, starts
`FF24 = 10` -- the old score *fades out under the load and the walk-in*, it is not cut; `7F5D`
(after the walk-in) stops it and loads the new one; `6270` starts that at the end of the first
frame (a boss map starts it at once, `6085..60E3`).  An unchanged index leaves the score alone.
`audio.c` keeps this as a device-independent model (`audio_model_*`: `[C8]`, `FF24..FF26`,
`[9F02]`), which the harness compares (`music_*` fields).  On top of it the `FF75` effects play on OPL channels 4 and
5, which the effect driver claims from the music through `INT 60h AX=6` when it loads
a patch and gives back when both of its tracks end — so the music's two top voices
drop out for the length of a sword swing exactly as on a real AdLib card.  Killing a
boss starts the `FF24 = 0x0A` fade-out.

**Tandy / PCjr (`--tandy`).**  `MSCJR.DRV` and `SNDJR.DRV` talk to the SN76496 at port
C0h, so the port runs their logic and feeds every byte they write into `sn76496.c`.
The music side (`msd.c`, `MSD_JR`) has the three Tandy tracks on chip channels 0-2:
`J 0613` turns pitch + octave into a 10-bit period (octave 0 and 1 are the same, and
their nine lowest notes C..G#, whose period would exceed 1023, are written an octave up;
`tools/msd2mid.py` maps them straight, which is why `test_audio` allows exactly that
difference), `J 083D` turns the envelope level, the channel attenuation and the fade
level into the 4-bit attenuation, instrument bytes 14 / 15 route a patch to the noise
generator, and the driver keeps shadow copies of every register so that `INT 60h
AX=2/3/5` can silence the chip and resend it.  `SNDJR` plays the 65 effects on chip
channels 2 and 1 and claims them (and the noise channel) from the music for as long as
the effect lasts, which is why the bass and the second voice drop out under a sword swing.
The music driver's own `/2` prescaler is part of the model here (it is reset on every
score start), and `INT 8` runs the sound driver first, then the music driver.
**Verification.**  The register traffic is compared byte for byte, with the `INT 8`
tick of every write, against the original driver code: `tools/jrtrace.py` loads
`MSCJR.DRV` at `:0100` and `SNDJR.DRV` at `:1100` in one 64 KiB segment, as the game
does, executes them with the Unicorn x86 emulator (a far call to `:0100` / `:1100` per
tick, `INT 60h` through the vector, `OUT C0h` hooked) and logs the writes.  All 14
cavern/town scores plus `zopn`, `zend` and `mfan` (30000 / 20000 ticks each, one to two minutes of
music), all 65 effects, and combinations (music with effects, preemption, F1/F2,
AX=3 pause, a fade, a score change mid-effect) are byte-identical, and `make test`
pins the hashes.  The DOSBox-X oracle (`machine=tandy`) was not used to capture the
chip: emulating the driver is the same evidence for the register stream (it *is* the
driver), and DOSBox-X's SN76496 is only a behavioural model of the chip, which this
port's core is too.  What is not covered is the analogue end — the chip's real
output level and filtering — and `SNDJR`'s ambient routine.

**Timing.**  The audio clock is the original's: the sample counter drives a 236.7 Hz
`INT 8`, the sound driver runs on every tick and the music driver on every second one
(118.35 Hz), and inside the music driver a score step happens on the ticks where
`acc += T` does not carry.  Nothing is tied to the frame rate.

**Verified.**  `--dump-audio` renders to a WAV without a sound card, which is how the
output was checked:

* `--music 4` (mus1, cavern 1) rendered for 135 s and auto-correlated on its
  amplitude envelope peaks at **47.13 s** — `msd2mid.py` reports a 47.1 s loop body.
  `--music 8` (mus5) gives **58.07 s** against 58.1 s, and `--music 12` (mbos) peaks
  at 23.17 s, exactly half of its 46.3 s body, because that body repeats internally.
  That is the whole chain — header, byte-code, tempo accumulator, OPL2, resampling —
  agreeing with the reference parser to about 0.05 %.
* Sound effects land where the requests do: with `--music -1` (effects only) and
  `--script "X4 .20 X4 .20 X4 .20 X4 .40"`, `--sound` logs FF75 = 03 at frames 2, 26,
  50 and 74 and the WAV has four bursts 2.03 s apart (the frame is 84.5 ms, so 24
  frames = 2.028 s), each about 550 ms long, with digital silence in between.
* Pitch: of the 2908 analysis frames of the mus1 render, 93.5 % of the dominant
  partial falls inside the `E2..D6` range `msd2mid.py` reports for that score and
  84.5 % lands on a MIDI note the score actually plays (the rest are FM sidebands).
  Separately `test_audio.c` measures a single OPL2 voice at 440 Hz and checks every
  note-on's f-number against its MIDI note.
* With the music off and no input the dump is **all zeroes** (peak 0), and rendering
  the same script twice is byte-identical.

**A finding about `tools/msd2mid.py`** (reported, not changed — it lives outside
`port/`).  `MSCADLIB.DRV`'s relative-volume opcode (`C0-CF`, at `06B3`) tests the
result with `test bl,0xC0`, so any attenuation above `0x3F` snaps to 0 — fully loud.
That is a bug in the shipped driver: `set_level` uses `attenuation >> 1` as a 6-bit
level, so the intended range is `0..0x7F`, and the STD/JR/MT builds all test `0x80`
instead.  It matters exactly once: zopn (the title music) opens with `E5 4F` and then
fades in with `C0`, and on AdLib the first `C0` jumps it straight to full volume.
`msd.c` reproduces the driver by default; `tools/msd2mid.py` models the intended
`0..0x7F` range, so `msd.c` has a `compat_msd2mid` flag that reproduces the tool and
`test_audio.c` uses it for the diff, with the real behaviour asserted separately.
The other 16 scores are unaffected.

## Playing it without a keyboard

`make playthrough` runs the two routes in `playthrough.c` and prints every objective
as it is reached:

```
[play] step 0: cmap: the King of Felishika (1000 gold)
[play] step 0 done in 128 frames (LIFE 80/80, EXP 0, GOLD 1000, keys 0)
...
[boss] defeated: 4 pokes applied, exit door at column 39, post-boss AI 0 / bank 0
route 2 (caverns 1-3 and their bosses): 14765 frames, 4752470 probe frames, 3 bosses, 26 doors, 3 shops
```

`./test_playthrough ../zeliard [--route 1|2] [-v] [--quiet] [--budget N]` runs them
directly; `-v` adds a position/LIFE/distance line every 50 frames, which is how the
navigator is debugged.  A route entry is
`{kind, a, b, menu, what, c}`:

| kind | meaning |
|---|---|
| `P_TOWN_SHOP` | walk to town column `a`, go in, answer the menus with `menu` |
| `P_TOWN_CAVE` | walk to town column `a` and take the cave door there |
| `P_TOWN_EDGE` | walk off the left (`a`=0) or right (`a`=1) edge |
| `P_CAV_DOOR` | reach the C00A door whose own cell is `(a,b)` and go through it (`a` < 0 = "the door this map has", for the exit door 72F1 creates) |
| `P_CAV_CELL` | reach map cell `(a,b)` — a chest, a Key, a boss reward, or a plain waypoint (arrival is one cell either way, so a waypoint really pins him) |
| `P_CAV_BREAK` | reach map cell `(a,b)` and swing until what is standing on it is gone — fight.bin's item state 0x10, the sword-breakable |
| `P_BOSS` | fight until the boss is defeated and 72F1 has run |
| `P_FARM` | patrol between columns `a` and `b` until EXP reaches `c` |
| `P_GOTO` / `P_TOWN_GOTO` | the shell call a door or a town gate makes.  Neither route uses `P_GOTO` any more; route 2's `P_TOWN_GOTO` at the head is not a leg but the character it starts from |

`menu` is one character per widget the shop opens, in order: `0`..`9` picks that row,
`y`/`n` answers a Yes/No, `c` cancels (which every shop reads as "Go outside").  So
Muralla's `"30yc"` is *Buy shield → the first shield → Yes → leave*.

## The five video drivers (`--video`)

`--video mcga|cga|cga2|ega|hgc|tandy` renders through any of the five original
drivers, at that driver's own screen size, and defaults to `mcga`.  The names are
the `videoDrv` set of `RESOURCE.CFG`, so `--video hgc` is the game running exactly
as `videoDrv:HGC` makes it run:

| `--video` | `videoDrv` | driver | screen | one 8×8 game cell |
|---|---|---|---|---|
| `mcga` | `MCGA` | GMMCGA.BIN | 320×200×256 | 8 px |
| `cga` | `CGA` | GMCGA.BIN, INT 10h mode 5 | 320×200×4, burst off | 8 px |
| `cga2` | `CGA2` | the same file, mode 6 | 640×200 mono | 16 px |
| `ega` | `EGA` | GMEGA.BIN | 640×200×16 | 16 px |
| `hgc` | `HGC` | GMHGC.BIN | 720×348 mono | 16 px |
| `tandy` | `TGA` | GMTGA.BIN | 320×200×16 | 8 px |

### Why one framebuffer is enough

The engine has always rendered into a single 320×200 byte-per-pixel buffer whose
values are **PC-88 colour pairs**, `left*8 + right`.  That is not a port
convention: it is literally what GMMCGA.BIN writes into A000, because GAME.BIN
`@A41B` builds the DAC as `DAC[l*8+r] = BASE[l] + BASE[r]`, so an MCGA pixel *is*
the pair (docs/VIDEO_DRIVERS.md §2.1).

Every driver's `[0x2044]` reads the *same* 48-byte PC-88 cells and differs only in
what it packs the pair into — the CGA table `@290B`, Hercules's byte-identical
`@2994`, Tandy's `@2999`, and, on EGA, nothing at all (`[0x2044]` @2E92 is a bare
`ret`, so the pair's two halves stay two separate 640-wide pixels).  So a mode is a
pure function of the pair buffer, and `port/video_*.c` is one file per driver
holding its colour tables and its screen geometry — no second copy of the engine,
and `--video` costs nothing until a frame is presented.

The three tables and the EGA palette block are re-read out of `GM{CGA,HGC,TGA}.BIN`
and `GAME.BIN` by `test_video` on every `make test`, so they cannot drift from the
originals.

### The parts that needed a capture to settle

* **CGA mode 5 is the *bright* burst-off palette.**  The driver never touches 3D9,
  and the BIOS mode set leaves the intensity bit on, so the four colours are CGA 0,
  11, 12 and 15 — light cyan and light red, not 3/4/7.
* **EGA shows sixteen colours, not sixty-four.**  GAME.BIN `@A3FE` programs the
  palette registers in PC-88 order from the block at `@A409`
  (`00 3F 24 12 1B 09 36 2D | …`), but a 200-line mode drives a CGA-class Color
  Display: R, G and B come from bits 2‑0 and the intensity line from the
  **secondary green** bit 4, so register `v` shows as 16-colour entry
  `(v & 7) | ((v & 0x10) >> 1)`.  The game's eight land on black, white, *dark* red,
  light green, light cyan, *dark* blue, yellow and *dark* magenta — the lopsided
  look the capture has.  (`machine=ega` and `machine=vgaonly` agree on this in
  DOSBox; `vgaonly` only differs in drawing into a 16-bit surface, which would make
  a capture RGB565-truncated, so `capture_video_mode.sh` uses `machine=ega`.)
* **Hercules lights a pixel at 0xAA, not white.**  Graphics mode has no bright bit;
  that exists only for text attributes.
* **Hercules geometry.**  The row helper `@2E11` is
  `line = 4*((y+28)/3) + (y+28)%3`, so game row 0 is line 37 and 200 rows cover
  lines 37..303.  The formula never yields bank 3 — the routines that step row by
  row notice they have walked past 0x5FFF, write the row *again* on that line and
  wrap to bank 0 of the next group, which is how three game rows come to occupy
  four Hercules lines.  The `+5` bytes of the helper are the 40 px left margin, so
  the 640-px game area sits at x = 40..679 of the 720-px screen.

### Ground truth per mode

`port/tools/capture_video_mode.sh MODE OUTDIR [seconds…]` is the harness: it copies
`zeliard/` per run (as `tools/run_dosbox.sh` does), rewrites `videoDrv` in the
copy, picks the DOSBox `machine=` the mode needs (`cga`, `ega`, `hercules`,
`tandy`), sets `scaler=none` and grabs the DOSBox window by its own id — so every
capture is at the driver's **native** resolution and nothing is ever rescaled into
a comparison.  `KEYS=` uses `tools/run_dosbox.sh`'s syntax.  The five captures in
`docs/screenshots/cavern_{cga,cga2,ega,hgc,tandy}.png` are the same MP10 entry
frame as `cavern.png`, taken with docs/DOSBOX_RECIPE.md recipe B.

Against them, `make verify` has **21 boxes**, and in every mode the box that
matters is the same one: **the whole 28×18-cell playfield, pixel for pixel**.

| mode | MP10 playfield | MP10 whole screen |
|---|---|---|
| `mcga` | 100 % | **100 %** |
| `cga` | 100 % | 98.20 % |
| `cga2` | 100 % | 99.09 % |
| `ega` | 100 % (hero aside, below) | 98.02 % |
| `hgc` | 100 % | 99.40 % |
| `tandy` | 100 % | 98.27 % |

The **town** was captured the same way, at the state `town.png` already pins
(Muralla at the map's right edge, scroll 179, Garland on column 209, walk frame
3 — the same `KEYS` minus the door taps, shot at 56 s).  Issue #34 closed the
gap the first version of this table showed (the playfield, whole 28×18 cells,
pixel for pixel against the capture):

| mode | Muralla playfield, before #34 | now | HUD bar + digits |
|---|---|---|---|
| `mcga` | **100 %** | **100 %** | 100 % |
| `ega` | 99.93 % | 99.93 % — 43 px of sprite outline | 100 % |
| `cga2` | 84.34 % | **100 %** | 100 % |
| `hgc` | 84.34 % | **100 %** | 100 % |
| `cga` | 79.32 % | **100 %** | 100 % |
| `tandy` | 76.05 % | **100 %** | LIFE bar 90 %, digits 100 % |

EGA never had a gap of this kind (it has no `[0x2044]` conversion), and the other
three were all one cause — the next section.  `make verify` has **19 more boxes**
for the town: EGA's playfield in four pieces around the two sprites, every
mode's LIFE bar and digit runs, and the whole playfield in CGA, cga2, HGC and
Tandy.

### What the pair buffer cannot reach

The whole-screen figures are short of 100 % for two reasons, and both are real
driver behaviour rather than an approximation:

* **mole.bin and the HUD's own colours.**  mole.bin is loaded raw and far-called
  once at boot *with the video mode in AL* (docs/ARCHITECTURE.md), so the two 48×200
  stone side frames, the 224×13 strip and the grey HUD panel are drawn by
  mode-specific code, not from cells; on Tandy, for instance, the pair `grn+grn`
  that MCGA blends to 0x1B comes out of the frames as colour E where the `@2999`
  table would give A.  The HUD's labels and place name are the same story: each
  driver writes them with a colour *constant*, and the constants disagree.  MCGA
  puts "GOLD"/"PLACE" in green 0x1B over a red 0x12 shadow; CGA uses the dither
  patterns 0x55/0xAA, so its label text is **cyan** where the pair table would say
  white; Tandy's 0xAA/0x44 agrees with the table on the green text but not on the
  shadow (nibble 4, not the C the table gives); its digit-box trough is colour 1
  where the pair is plain black; and the place name's blue shadow 0x2D becomes
  black on CGA and colour 8 on Tandy rather than the blue a pair lookup gives.
  (Every one of those is what docs/VIDEO_DRIVERS.md §2 already records the drivers
  doing — the capture only confirms it.)  None of it is derivable from a pair, so
  those pixels differ.  The HUD parts that *are* pairs — the LIFE bar and the
  GOLD/ALMAS digit runs — are 100 % in every mode and are in `make verify` (Tandy's
  LIFE bar is the one exception: `and 0x77 / or 0x11 / 0x99` nibble masks compose
  it, so it is not a pair lookup either).
* **EGA outlines a sprite in 640ths.**  gfega draws a 2 bpp sprite at the full
  640-px width, so its `vec_20` outline can put a lit pixel on one half of a pair;
  gfmcga can only dilate by whole 320-px pixels.  On the MP10 entry frame that is
  **twelve pixels** of Garland's own edge, all inside x 306..321 (and 43 px around
  the two sprites in the town) — which is why the EGA playfield is covered by
  boxes around the sprites rather than one box.
* **The town has its own colour tables per driver (closed by #34).**  The town
  is drawn by `gt*.bin`, a renderer per mode, and it does *not* reuse the tables
  `[0x2044]` applies to the cavern.  Two things differ.  (1) The tile and sprite
  cells are converted by the overlay's own 64-entry pair table (gtcga `@3D0B`,
  gthgc `@3C24`, gttga `@3DCB`; EGA has none): gtcga's and gthgc's differ from
  GMCGA's `@290B` in three entries (blk+red 2 -> 0, red+wht and wht+red 3 -> 2),
  gttga's is the same as GMTGA's.  (2) The backdrop painters `ympd.bin` and
  `ckpd.bin` never see a pair at all: they read the art's two bit planes and
  colour each 4-bit (left, right) index through a 16-entry table of their own
  per driver (CGA/HGC `@3432`, `@36B6`; Tandy `@357D`, `@38C7`, `@38D7`; ckpd
  `@3753`, `@3497`, `@38D0`, `@3654`).  The CGA mountain table ignores the left
  half of the pair entirely.  Neither is a function of the MCGA pair, which is
  why the first measurement showed pair `blu+blu` (0x2D) as CGA 1 through `@290B`
  and CGA 2 on the real screen.

  The fix keeps the pair buffer and tags the pixels: bits 6-7 of the byte are
  free (every consumer already masks `& 63`), so `FB_GT` marks a gt tile or
  sprite pixel and `FB_BD_YM` / `FB_BD_CK` a backdrop pixel, with the usual MCGA
  pair left in bits 0..5.  The backdrop's index is recoverable from those bits
  once the row says which painter wrote it (mountains y < 142; the two ground
  strips at y 142 and 150, which pack the planes differently).  MCGA and EGA
  ignore the tag, so their output is unchanged; CGA, cga2, HGC and Tandy ask
  `video_town_pixel()` (video.c).  `test_video` reads all twelve tables back out
  of gt*.bin / ympd.bin / ckpd.bin.  What is verified against a capture is
  Muralla (ympd); ckpd's tables are checked against the binaries and its bit
  layout was read from the disassembly, but no underground town has been
  captured in the other modes.

  The cavern is unaffected: gfcga's, gfhgc's and gftga's tables *do* agree with
  the pair table's image of gfmcga's — every cavern sprite is exact in every mode.

None of this affects a cell, a tile or a scroll offset, which is why the cavern
playfield is exact everywhere.

### Cutscenes in every mode (#34)

`--intro`, `--ending` and `--intro-act` honour `--video`.  The cutscenes do not go
through the pair buffer: they draw through `gd{ega,cga,hgc,tga,mcga}.bin`
(ZELRES1[1..5]), each with its own palette routine, and `gd.c` keeps its frame as
the MCGA byte `l<<4 | r` and converts at present time through the tables
`video_gd.c` reads out of the matching overlay (CGA/HGC/Tandy: a 256-byte table per
record 1..9; EGA: 16 palette registers per record).  Where the builds *write*
different values than gdmcga, `gd.c` follows them: the logo's `ao` planes and the
corner ornaments in gdcga/gdhgc (docs/CUTSCENES.md §7), per-pixel masks in gdega,
the video drivers' own putchar colours, and gdega's 16-px font stream.

Ground truth is DOSBox-X captures of the real game at 36 moments of the opening
(prologue, demon, title, STAFF credits, storm demo) in each driver
(`tools/capture_video_mode.sh`, `tools/compare_gdshot.py`, docs/DOSBOX_RECIPE.md §10),
the whole screen compared at the driver's own size, best-aligned frame:

| mode | before (cutscenes ignored `--video`) | after: shots at 100 % of 36 | worst shot | mean |
|---|---|---|---|---|
| mcga (unchanged) | 29 / 36 | 29 | 97.69 % | 99.82 % |
| cga | 8 shots: mean 72.9 % (35.8 % on the title) | 33 | 97.44 % | 99.90 % |
| cga2 | 0 % (a 640x200 screen against a 320x200 frame) | 33 | 98.32 % | 99.92 % |
| ega | 0 % (the same) | 35 | 99.91 % | 99.99 % |
| hgc | 0 % (720x348 against 320x200) | 34 | 99.37 % | 99.97 % |
| tandy | 8 shots: mean 72.7 % (36.6 % on the title) | 31 | 98.05 % | 99.91 % |

The shots below 100 % are the scrolling text mid-step (MCGA has the same ones: the
DOSBox scroll does not land on a port frame).  (The ~100 px of corner scrollwork on the Tandy
title were gdtga's ornament row ORing *converted* pixels, not pairs (`37C9`); the title is now
whole-screen 100 % in `make verify`.  MCGA no longer rests on those captures: `opdemo_intro`
diffs the real game's whole opening against the port at all 7439 waits, docs/HARNESS.md §6.)  Twenty of the captures are in
`docs/screenshots/gd_<mode>_<scene>.png` and in `make verify`.  What is *not*
verified: the ending (a DOSBox run reaches it only after killing Jashiin; the
video-mode logic it shares with the opening is, its own typewriter text and cursor
are not), and the storm's lightning flash in the three 320-wide modes (record 0 has
no table there).

## Design notes

* **Direct SAR reading.**  Both the archive format and the RLE engine are ~150
  lines of C, so the port loads `ZELRES*.SAR` itself instead of depending on a
  Python pre-conversion step.  The extracted/ tree stays a research artefact.
* **The ring buffer is kept.**  fight.bin's collision tests are pointer arithmetic
  over a 36×64 byte ring with one wrap; several original quirks (a `-1` at ring
  column 0 landing in the previous row, door/fixture cells living only in the ring,
  the camera re-centring by scrolling) depend on it, so the port reproduces the
  ring rather than testing the map grid directly.
* **Two engines, one player record.**  `Game` holds both the cavern state and the
  STDPLY player page (gold, HP, keys, story flags); `Town` points at the same `Game`,
  exactly as the original's mode-0 overlay swap keeps BASE:0000 in place.
* **Fixtures are a live copy.**  Elevators and the fixture-C platforms move, so the
  port copies the map's lists into `Game.fix[]` and restores the map grid under a
  fixture's previous position each frame before drawing it at the new one.
* **Frame model.**  `game_step()` is one iteration of the 629C main loop; every
  `frame()` calls the `present` callback, which draws, waits out 4×speed ticks of the
  236.7 Hz timer and refreshes the input bits.  `town_step()` is the 61FC loop with the
  same callback.
* **Cell-granular everything.**  No sub-cell positions exist anywhere (8 px steps,
  ≈11.8 fps at speed 5); smoothing would be a deliberate deviation for later.

## Ground truth

`make verify` compares 235 boxes of headless renders against the DOSBox captures
in `docs/screenshots/`; all of them are at 100 % — `tools/compare_shot.py` exits
non-zero on anything less, so the target fails on the first regression — and
**eight** of them are the whole 320×200 screen — including all five intro captures (`intro_prologue`,
`intro_demon`, `title`, `demo_balcony` and `demo_dialogue`), which the port
reproduces pixel for pixel, frame and all.  It then runs
`tools/compare_gdart.py`, which diffs the port's own gd decoders against
`tools/grp2png.py`'s over all 31 intro/ending resources and every one of their
sub-images.  Five of the captures were
taken for this milestone, and getting them is worth writing down because it also
**validated the save format end to end**.

### The `.usr` round trip

`port/` writes `NAME.USR` in kenjpro A862's own format — a raw 256-byte image of
`BASE:0000`, no header — and the file the port writes **loads in the real game
under DOSBox**.  The page carries the hero's town position as well as his
record: `[80]` scroll_col, `[83]` hero_scr_col, `[C2]` facing, `[E7]` walk frame
and `[C4]` the town map, so a restore resumes exactly where the save was taken.
`town_page_push` / `town_page_pull` (town.c) keep the port's `Town` and the page
in step; `--save NAME` writes the file for whatever state the command line sets
up and `--load NAME` restores it, entering the town `[C4]` names at the column
`[80]`/`[83]` name, which is what GAME.BIN A1CB + town.bin's boot entry do.

Loading one in the original:

```
tools/run_dosbox.sh OUT ...           # with the single .usr copied into OUT/dos/zeliard/
KEYS="6:Return 9:Return 16:Return     # recipe A: skip the intro, stand in the castle
      22:F7 24:+y 24.15:-y            # F7 -> "Restore Game / Sure?(Y/N)" -> y
      28:+Down 28.15:-Down            # the file list is {Re-Start, <your .usr>}
      30:+space 30.15:-space          # Space copies the highlighted name into the box
      32:+Return 32.2:-Return"        # Enter accepts; GAME.BIN restarts in restored mode
```

Keep exactly **one** `*.usr` in the directory so the list is unambiguous.  The
restore is done by ≈40 s (the game reloads GAME.BIN and the town map).

### Reaching the deep captures

The restore always lands in a **town** (GAME.BIN A097 loads the map `[C4]` names
and jumps into town.bin), so the trick is to pick a town whose gate or edge
comes out next to what you want.  Satono Town is the useful one: both its edge
exits are cavern entries (`stmp` `[C007]`: flags 0x81 → cave record 0, flags
0x80 → record 1).

| capture | save | in DOSBox |
|---|---|---|
| `cavern2.png` — MP20 "Cavern of Peligro", MPP2 | Satono, column 210 | hold Right 0.5 s: off the right edge → MP20 (6,62) |
| `cavern2_corridor.png` — MP20 thirty columns in, at (37,12) | Satono, column 210 | the same, then hold Right 7 s: the column-16 pit, then east along the rows 9-14 corridor to the enemy at (38,13) — see "Walking cavern 2 under DOSBox" |
| `cavern3.png` — MP30 "Cavern of Madera", MPP3 + two enp5 enemies | Bosque, column 142 | tap Up: the cave gate at column 142 → MP30 (185,19) |
| `boss_cangrejo.png` — MP1D, the Cangrejo fight | Satono, column 5 | tap Left: off the left edge → **MP10 (128,33)**, then walk right 13 columns to the unlocked boss door at (141,32) → MP1D |
| `town_satono.png` — Satono Town, the ckpd underground backdrop | Satono, column 5 | the restore itself |
| `restore_menu.png` — Felishika's Castle with the F7 name box | — | recipe A + F7 |
| `cavern_sword.png` — **MP10's MURALLA door with Garland mid-swing** | — | recipe B, then `57:+space 57.08:-space` (Space is the sword underground) and a capture 0.15 s later — see "The sword was never drawn" |

The scan into MP1D is the edge-stop-and-scan pattern again, but with **1.3 s
between the pairs**: `Up` is *jump* in a cavern and a jump takes about ten
frames, so a scan at the town's 0.45 s spacing spends every input mid-air.
`port/zeliard --map 0 --pos 128 33 --script "R13 .2 U2"` shows the port doing
the same walk, and the port agrees with the original that only columns 141 and
142 open the door.

The captures are `import`ed at 640×480 and reduced with `convert -sample
320x240` — a **nearest-neighbour** reduction.  `-resize` interpolates and turns
every exact-pixel comparison into a ~25 % match; that cost an hour once.

### Every town is a door into the second half of the game

The "only Satono is useful" reading above was wrong, and it was what made
caverns 4-9 look out of reach.  A town map's `[C007]` **exit** records and its
`[C009]` **door** records both index the same `[C00B]` cave table, and *every*
town has cave records — so a `.usr` that names any town map in `[C4]` and any
column in `[80]`/`[83]` puts the hero one edge step or one `Up` away from a
cavern the port had never been checked against.  `port/` writes exactly such a
save; the restore recipe above is unchanged.

| town | how it reaches a cavern |
|---|---|
| Muralla (1) | the gate at column 205 → MP10 (61,7) |
| Satono (2) | left edge → MP10 (128,33) *(the boss shelf)*; right edge → MP20 (6,62) |
| Bosque (3) | column 142 → MP30 (185,19); column 7 → MP31 (149,14) *(the columns are the town's, the coordinates the cavern's — they are not the same number)* |
| **Helada (4)** | left edge → **MP40** (86,22); right edge → MP41 (16,22) |
| **Tumba (5)** | left edge → **MP50** (94,11); right edge → MP50 (131,10) |
| **Dorado (6)** | left edge → MP61 (31,6); right edge → **MP60** (315,49) |
| **Llama (7)** | column 269 → MP70 (1,22); column 8 → MP70 (152,7); **column 222 → MP73 (27,13), cavern 7's boss room** |
| **Pureza (8)** | left edge → **MP80** (111,21) |
| Esco (9) | column 205 → MP81 (123,6) |

Eleven captures have been taken that way and all eleven are in `make verify`
(and the same trick reaches every *shop* — see "The shopkeepers' `[A002]` idle
hooks", which added seventeen more):

| capture | save | in DOSBox |
|---|---|---|
| `town_helada.png` | Helada, column 86 | the restore itself |
| `cavern4.png` — MP40 "Cavern of Glacial", the ice tileset | Helada, column 4 | hold Left 2.5 s: off the left edge |
| `town_tumba.png` | Tumba, column 4 | the restore itself |
| `cavern5.png` — MP50 | Tumba, column 4 | hold Left 2.5 s |
| `cavern6.png` — MP60 "Cavern of Tesoro" | Dorado, column 210 | the restore lands on the last walkable column, and town.bin takes the right-edge exit itself |
| `town_pureza.png` | Pureza, column 4 | the restore itself |
| `cavern8.png` — MP80 | Pureza, column 4 | hold Left 2.5 s |
| `town_llama.png` | Llama, column 222 | the restore itself |
| `boss_paguro.png` — **MP73, cavern 7's boss "Paguro"** | Llama, column 222 | tap Up: the town door at 222 is a *cave* record and it opens straight into the boss room |
| `cavern7.png` — **MP70 "Cavern of Caliente"**, the lava tileset | Llama, column 8 | tap Up: the column-8 door → MP70 (152,7) |
| `cavern8b.png` — **MP81 "Cavern of Milagro"** | Esco, column 205 | tap Up: the column-205 door → MP81 (123,6) |

So a boss capture no longer needs a long cavern walk at all: Llama's column-222
door is a boss room's front door.  The port reproduces `boss_paguro.png` **from
Llama Town itself** now — `--town 7 --town-col 222`, tap Up, frame 40 — at 99.7 %
of the whole playfield and **100 %** in all six boxes; the residue is the boss
sprite's own animation phase.  The left-wall band that used to differ was a port
bug in how a cave record's row is read, and it is fixed (see "The MP73 entry
column").

The last two maps a town door reaches are captured too, and both reproduce: MP70
at `--map 0x12 --pos 152 7` and MP81 at `--map 0x18 --pos 123 6`, each 100 % over
everything but the sprites at a different animation phase (MP70's sky sparkles,
MP81's three hanging enemies).  Cavern 7 is the heat cavern, so half the frames
of the MP70 run carry `704F`'s "It's too hot !!" box; the capture is one of the
frames in between.  `make verify` is 149 comparisons now (the six new ones are
`cavern2_corridor.png`, below).

The only boss door still out of reach this way is MP6D's at (309,41), six
columns from where Dorado Town drops into MP60 but eight rows up and locked.

## What is left of milestone (e), and after

1. **Cavern 1's intended route, found — and two port bugs with it.**  The
   entrance is no longer an island: from the Muralla gate the survey now reaches
   **1073** of MP10's 1542 nodes and, of the six doors, the MURALLA door back out
   **and (159,50) into MP21**.  What was hiding it:
   * **`scroll_right` (68A0) filled the ring's new column from the *old* `[80]`.**
     The original does `inc word [0x80]` *first* and only then `mov ax,[0x80];
     add ax,0x23` for the column it writes into ring column `0x23`; the port
     wrote `scroll_col + 0x23` before the increment, i.e. one map column short.
     Because every later scroll shifts that column inwards, the error spread
     across the whole ring: after walking east the hero's own collision cell was
     the map cell *west* of where `[80]` said he was.  Nothing caught it — the
     start-of-map captures are all taken before any scrolling and the renderer
     reads the same (wrong) ring — but it made the survey graph and the live
     physics disagree everywhere, which is what the navigator kept tripping over.
     `test_physics.c`'s "scroll ring" case walks 40 columns each way and diffs the
     whole ring against the map after every step.
   * **the survey never hung the hero on a ladder.**  `standable()` counts a cell
     with no floor as a node when a ladder is in the hero's body column (which is
     what 62DB's `ladder_step` keeps him on), but the probe placed him there with
     `[FF39]` clear, so gravity dropped him on frame 1 and every such cell looked
     like a hole.  `probe_grab_ladder` now leaves him the way `ladder_mount`
     (65C5) does.  MP10's col-165 and col-112 ladders — the way down from the
     entrance shelf — were entirely invisible before.

   The route the map intends is now readable off the graph, and it is not a walk
   to the boss door at all:

   > Muralla gate → MP10 (61,7) → the long way round to **door 5 at (159,50)** →
   > MP21 (79,50) → MP21's **(15,50)** → back into MP10 at **(95,50)** → the
   > **Key** item at (99,41) → the *locked* door at **(26,15)** the Key opens →
   > MP1D → Cangrejo → the exit door 72F1 puts on the hero's column → MP10
   > **(141,32)**, the boss shelf → the **(128,32)** door → Satono Town.

   That is why MP10's header start is (26,16), the cell beside the locked door,
   and why (141,32) and (128,32) sit on a 32-node shelf nothing else reaches: the
   shelf is where the boss room lets you *out*, not how you get in.  MP20 is built
   the same way — locked door 3 at (171,54) in, unlocked door 4 at (190,47) out
   onto the shelf that carries door 5 to MP30 — and its header start is at door 3
   as well.  `PLAY_ROUTE_BOSSES` now walks cavern 1 for real (Satono's left edge →
   the shelf → (141,32) → Cangrejo → the exit door), and the topology above is
   asserted in `test_playthrough.c`.

   **The whole lap is walked now.**  `test_playthrough`'s "fixture rides" case
   runs the navigator from the Muralla gate to door 5 at (159,50) — about three
   hundred macros, a full lap of the 240-column ring — and it arrives in ~1050
   frames.  What was in the way was not the planner and not, in the end, a
   platform's *phase*: it was **82B4**, the engine's own "is the hero riding this
   platform" test, which the port had a column out ("Corrections found while
   walking cavern 1", below).  A rightward ride therefore walked him off the platform's leading end,
   and the navigator's own `step_walks_off` guard could not catch it because that
   was a column out too, in the same direction: it tested the cell the hero was
   *standing* on rather than the one he was stepping onto, so it never once fired
   on a step off the right-hand end of anything.  MP10's row-0 floor stops at
   column 117 and the fix[5] platform bridges 118-129; every lap the hero walked
   into the gap and fell through the ring wrap.

2. ~~**The remaining town machinery: the shopkeeper idle hooks.**~~  **DONE** —
   see "The shopkeepers' `[A002]` idle hooks" below.
2a. ~~**Where cavern 2 stops: route 2's last `P_GOTO`.**~~  **DONE** — see
   "How MP21 crosses" below.  Route 2 has no assisted leg left.

### How MP21 crosses, and how cavern 2 is meant to be played

Cavern 2's boss door, cavern 3, Bosque and everything past them hang off one
door — MP20's (146,35) into MP21 (66,35) — and for four sprints the survey
reached neither side of it.  It does now, and the way through was never in
MP20 at all.

**The progression, read off the door and Key tables.**  Caverns 1-3 hold
**exactly seven locked doors** — MP10 (26,15) and (128,32), MP20 (95,35),
(171,54) and (205,47), MP31 (188,20) and (192,4) — and **exactly seven Keys**:
four lying in the maps (MP10 (99,41), MP20 (89,44) and (149,44), MP30
(133,55)) and one handed back by each of the three boss rooms on the second
visit.  One Key per door, and **MP20's (95,35) is in the list** — the door the
port could never use.  The doors are also colour-coded, and the colours are in
the DCHR letter tiles the arch draws (`78DD`, cell `0x61 + (letter & 7)`): **A
and E magenta, B red, C blue, D green.**  Read that way the plan of every
cavern is the same — a red B door, locked, into the boss room; a blue C pair
between the cavern's two halves; a magenta A door, locked, out to the town or
on to the next cavern; and green D doors back to the cavern before.

Satono's own villager (`stmp` script 3) then says how cavern 2 works, in as
many words:

> If you fall down the stone slab in front of the blue door, you will see a
> green door nearby.  Don't go through that door under any circumstances — it
> is a doorway to the past.

The blue door is MP21's (66,35); the "stone slab" is MP21's `fix[0]`, the
elevator at column 47 parked at row 36 flush with the rows 33-36 ledge that
door opens onto; and the green doors are MP21's (15,50) and (79,50), which are
**cavern 1's**.  So the elevator is meant to be a one-way drop out of cavern 2
into cavern 1's level — exactly what the port models — and the traffic through
MP21's east half runs *west to east and downward*, never up.  Which leaves only
one way in, and it is the one the Key accounting already named:

> Satono → MP20 (6,62) → the Key at **(89,44)** → the locked **(95,35)** →
> MP21 **(14,36)** → *across MP21* → MP21 **(66,35)** → MP20 **(145,36)**, the
> row-36 corridor → the second Key at (149,44) → the locked boss door (171,54).

**And MP21 is crossed through the ring's *column* wrap.**  MP21 is 96 columns
of cylinder, and the west end of the bottom-left pit is the east end of the
map:

> (14,36) → west along the row-36 corridor and down into the pit → the
> **column-13 ladder** to (12,56) → a step *west* onto **`fix[2]`**, the
> platform that patrols row 61 between columns 1 and 14 over a floorless gap →
> ride it to its west limit and step onto its outermost cell at **(0,58)** →
> **jump left off column 0**: the ring wraps and the hero lands on the row-59
> shelf at **(94,56)** → the far-east ladders (columns 90, 92, 94) up to the
> row-39 level → west along the rows 33-36 ledge to the (66,35) door.

That is about a thousand frames of walking from (14,36) to the door with nobody
at the keyboard, and MP21 is one component now: the survey reaches 594 nodes
from (14,36) and the same 594 from (65,36), where before the west half saw 320
and could not reach the 259 the east half added.

**What the survey was missing** — two things, both in `nav.c`, and both about
`fix[2]`:

* **A ledge beside a patrolling platform was only ever probed with the platform
  going one way.**  `probe_fixture_for` already brought the platform alongside
  such a node so the step onto it would exist at all, but `ndir` was 2 only for
  a node the platform *holds up*.  The step west off the column-13 ladder at
  (12,56) is a two-row drop, and it lands on `fix[2]` only while the platform
  is travelling **left**; probed rightward the hero falls straight past it into
  the pit, which is the only edge the graph had.  A ledge is probed both ways
  now — but only when the platform is *below* it.  One level with it is a step
  across, which the single-direction probe already covers, and probing that
  twice gates the ledge's ordinary walks on two different platform positions:
  doing it unconditionally cost MP30's column-58 ladder, where the hero spent
  the whole frame budget jumping at the row-7 gallery.
* **There was no two-frame walk macro.**  The table had a one-frame nudge and a
  four-frame walk and nothing between, and stepping onto a moving platform's
  *outermost* cell takes exactly two: one frame does not leave the cell the
  hero started in, so `run_macro` settles where it began and no edge is
  recorded, and four carry him off the end into thin air.  `R2`/`L2` are macros
  17 and 18 now, and (1,58) → **(0,58)** is the edge they buy.

Everything on the far side was already in the graph, including the wrap jump
itself: (0,58) → (94,56) had been sitting there as a "hop L" edge out of a node
nothing could reach.

**How it was found.**  Not by more staring at the frontier — by fuzzing the
engine.  `closure` seeds a set with every node the survey reaches from (14,36),
then runs the real `game_step` from each of them with random directions changed
every eight frames, adds every *settled* cell that comes back, and repeats until
the set stops growing.  From MP21's west half it reaches all 259 of the east
half's nodes in nine passes and eight seconds, and the very first crossing it
found — replayed deterministically — is the jump above.  Two things had to be
switched off for it to mean anything: the door callbacks (the hero walks
through MP21's (15,35) and comes back into a different map, and every node
lookup after that is nonsense) and the enemies.

**What the frontier looked like before, and why none of it was the answer.**
The MP20 half of the search stands as written and is worth keeping, because it
is what ruled MP20 out.  Call *A* what Satono's right edge reaches in MP20
(1046 of the map's 1467 nodes) and *B* what MP20 (145,36) reaches (1327).  The
281 nodes of *B \ A* are the row-36 corridor and its column-157 elevator, the
column-107 and column-109 ladders, the row-50 level, the lava lake at row 54,
the row-52 and row-55 shelves and the column-124/128 elevator shafts — and
sweeping every A node against every B-only node, the **only** places the two
sets come within four cells of each other are three elevator shafts and two
walls:

| | where | what |
|---|---|---|
| MP20 `fix[1]` | column 124, record row 61, shaft 57..63 and 0..7 | A walks the row-5 corridor under its bottom |
| MP20 `fix[4]` | column 157, record row 39, shaft 35..45 | A walks the second Key's pocket under its bottom |
| MP21 `fix[0]` | column 47, record row 36, shaft 32..44 | cavern 1's row-45 floor is under its bottom |
| MP20 column 105 | rows 33-34 free, nothing else below the row-31 ceiling | a two-row slot, and column 106 is solid rows 28-41 behind it |
| MP20 column 107 | solid rows 52-56 and 58, one free cell at row 57 | the lava lake's west shore |

Every one of the three elevators is parked flush with a ledge *above* and stops
one row above a floor the hero already walks — and every one of them is a
**one-way drop**, because `7FB1` only *draws* a fixture-A record and `7FDC`
(down) and `8074` (up) are the only code that moves one: both call `814C`,
which compares the three cells at `hero_cell + 0x6D` to `0x40/0x41/0x42`, so
the platform has to be under the hero's feet before it will go anywhere.  There
is no "call the lift".  `8109` then finds the record by matching the hero's own
map column and feet row exactly, so there is no range search either.  Checked
against `ndisasm`, not assumed — and `stmp` script 3 says the same thing about
`fix[0]` in English.

Also ruled out, each with its own evidence: the Feruza shoes (`max_rise` 4 —
and no map in the game carries an item state `0x1E`, so they cannot be had in
caverns 1-3 at all; surveyed with `shoes = 1` MP20's A is 1045 nodes, not
1327); conveyors (walking *against* the belt is refused at `67DA`/`6655`, and
`695A` skips `6A67` entirely while `[FF3D] & 0x80` — so a rising hero keeps the
last frame's `[FF42]`, which is why a jump up MP20's column-190 scree gets one
column and falls back); door arches punching through rock (`78DD` writes cells
≥ 0x49, which are passable, but a sweep of all 90 doors in the game found not
one arch cell over a solid map cell); the maps' own `C00C` conditional pokes
(MP20's and MP21's touch only door letter bytes and picked-up items, never the
tile stream); standing on an enemy (`6B76` really does let a `type & 0x80`
object hold the hero up, but the only three in MP20 and MP21 are the item-state
`0x10` breakables at (47,63), (179,24) and MP21 (17,43), none of them near the
frontier); the `[C017]` message chests (there are two in the whole game and
they say "Danger!! Don't open the box ahead." and "It is the biggest tree");
the Kioku Feather (`A58B` leaves 8 in `[FF4B]` and `729C` sends the hero back
to the last *town*); and the spells, which only damage.

**And the route-order lead is dead, with a proof.**  MP30 (21,6) → MP20
(204,48) does reach 1356 nodes, more than B — but nothing can get to MP30 before
cavern 2's boss.  Sweeping every door in all 31 cavern maps: exactly three lead
into MP20 and four into MP21, and of those seven only **one** comes from
outside cavern 2 — MP30's (21,6), which is the far side of MP20's *locked*
(205,47).  The only other way to MP30/MP31 is Bosque, and Bosque has **no edge
exits at all**; its two cave records are MP30 and MP31 themselves.  So cavern 3
cannot precede cavern 2's east half, and the entrance side has to open it.
`test_playthrough.c`'s "progression graph" case asserts all of it.


### Walking cavern 2 under DOSBox

`docs/screenshots/cavern2_corridor.png` is the first ground truth taken from a
scripted **walk** rather than from a map's entry frame, and it is what closed
the question of whether the port's MP20 differs from the original anywhere the
old captures did not look.

```
port/zeliard --dir OUT/dos/zeliard --town 2 --town-col 210 \
    --level 40 --life 2000 --sword 6 --shield 6 --gold 40000 --save ZCAV2
KEYS="6:Return 9:Return 16:Return 22:F7 24:+y 24.15:-y 28:+Down 28.15:-Down \
      30:+space 30.15:-space 32:+Return 32.2:-Return \
      44:+Right 44.6:-Right 50:+Right 57:-Right" \
  tools/run_dosbox.sh OUT 42 46 48 50 52 54 56 58 60 62 64
```

Recipe A + the §9 restore, then 0.6 s of Right walks Garland off Satono's right
edge into MP20 (6,62), and seven more seconds of Right drop him into the
column-16 pit and walk him east along the rows 9-14 corridor until the C010
enemy record at (38,13) stops him at **(37,12)**.  The port reproduces that
frame at 99.50 % with the hero masked; the only differing pixels are the two
enemies standing beside him, and six boxes clear of them are 100 %:
everything west of Garland, the ceiling band, the row-15 floor, the east end,
the HUD PLACE box and the right stone frame.

Two things that capture proves and no earlier one did: MP20's **row wrap** is
real in the original as well as in the port (the entry band at rows 55-63 and
the corridors at rows 0-14 are one continuous strip, which is why Garland
enters at row 62 with his feet on row 1), and the parallax backdrop is correct
at a *scrolled* offset (`scroll (21,2)`), not just at a map's entry position.

The port's own equivalent is `./zeliard --map 2 --pos 6 62 --level 40
--life 2000 --sword 6 --shield 6 --script "R160"`, which stalls one column
earlier, at (36,12), because its copy of the same enemy is one step further
west when they meet.

3. **The rest of the sound**: the MT-32 driver (`MSCMT.DRV` over blob A, which
   `tools/msd2mid.py --mt` already decodes); `SNDADLIB`'s `15A3` and `SNDJR`'s `1656`
   ambient/proximity routines, which
   needs `FF08` (fight.bin `774E`) to be computed first; and the Esc pause box, which
   is the only caller of `INT 60h AX=3`.
4. **More ground truth.**  Caverns 4, 5, 6 and 8, four more towns and cavern 7's
   boss are now captured and in `make verify` (see "Every town is a door into the
   second half of the game" above); no long scripted cavern walk was needed after
   all, because every town's `[C00B]` cave records put a cavern one step from a
   restore.
   `docs/screenshots/menu.png` turned out to be a capture of the **select.bin status
   screen** (Enter in Felishika's Castle on a fresh game), not a shorter town menu, and
   `make verify` diffs the port's own status screen against it.
   MP70 and MP81 are captured now (see the table above), which is every map a
   town door reaches; what is left uncaptured is a town dialogue box and the nine
   bosses other than Cangrejo and Paguro, whose rooms have no town door.
   `docs/screenshots/shop_armour.png` was captured for milestone (d) with
   `KEYS="6:Return 9:Return 16:Return 20:+Right 27.5:-Right"` followed by 26
   `+Right`/`-Right` + `+Up`/`-Up` tap pairs at 0.45 s intervals from 28 s
   (docs/DOSBOX_RECIPE.md §5's edge-stop-and-scan pattern, scanning *right* from the
   Muralla entry to the first door at column 39), captured at 43 s.

## What 72F1's third poke is for: the boss reward, and the second visit

Every `mpNd` boss room hides its reward behind the same trick, and the trick is
why the reward looked unreachable.

A boss room's level record ends with 7351's `{u16 addr, u16 val}` list.  For
MP1D it is four entries:

```
[C010] = C224     the post-boss object list: one 16-byte record, a Key
[C00A] = C1B6     the post-boss door list: one door, on the hero's column
[C226] = FF05     that record's +2/+3: row = 5, rcol = 0xFF
[0000] = FFFF     the story flag "Cangrejo is dead"
```

The `.mdt` image has that same record at row **16**, two rows above MP1D's only
floor at 18 — exactly where a standing hero walks into it.  The third poke lifts
it to row 5, thirteen rows up in empty air, and it is the *only* thing that puts
it out of reach.  MP2D, MP3D and MP5D are poked to 13, MP6D to 5, MP8D to 0;
MP4D, MP73, MP7D and MPA0 carry no reward at all and have no such poke.  So the
poke is not a mistake and the field is a ring row: **72F1 deliberately parks the
reward out of reach for the rest of that visit.**

The last poke is the answer to why.  It writes a byte in the player page's
story-flag area (`[00]` for cavern 1, `[08]`, `[10]`, `[18]`, `[20]`, `[28]`,
`[30]`, `[32]`, `[47]` for the rest — one per boss room, eight apart), and the
room's *own* `[C00C]` patch list (6BFC, applied every time a map is loaded from
disk) keys off precisely that byte:

```
MP1D  if page[00] & FF:  [C010]=C224  [C00A]=C1AA  [C20D]=0000  [C20A]=0009
```

* `[C010]` is the same object list — but this is a *fresh* copy of the image, so
  the Key is back at row 16, on the floor.
* `[C00A]` is `C1AA`, which is `C1B6` minus one 12-byte record: the list now has
  **two** doors, the exit one 72F1 rewrote *and* an ordinary door at (27,14) back
  to MP10 (26,15).
* `[C20A]` rewrites the level record's byte 0 from `99` to `09`, clearing bit 7 —
  the room is not a boss room any more — and `[C20D]` swaps the AI and enemy
  banks for the post-boss pair.

So the room is meant to be entered **twice**.  The first visit is the fight and
ends through the exit door 72F1 puts on the hero's column, onto the shelf outside
(MP10 (141,32), MP20 (190,47), MP31 (174,4)); the second is one step back through
the door that is already standing beside him there, into a quiet room with the
Key on the floor.  Two further `[C00C]` records finish the job: one keyed on the
item's own flag (`page[02] & 08` in MP1D, written by 914C when the Key is picked
up) disables the record so it never comes back, and one keyed on the exit door's
story flag clears that door's `+8` bit 7 so the Tear of Esmesanti cutscene plays
only once.

And the Key is the one the *next* locked door wants: MP10's (128,32) into Satono,
MP20's (205,47) into MP30, MP31's (188,20).  `PLAY_ROUTE_BOSSES` now walks all
three of those chains, and `test_boss.c`'s "boss reward" case asserts the whole
mechanism for MP1D, MP2D and MP3D — fresh (no doors, no objects, a boss room),
after the boss (two doors, no boss bit, the Key at its image row above the floor,
the parked row empty air), and after the pickup (the record retired).

**docs/FIGHT.md's "Unresolved" caveat on this can go** — see "Doc corrections"
at the end of this file.

## The shopkeepers' `[A002]` idle hooks

town.bin's `idle_poll` (7042) ends with

```
0000705A  F606427CFF        test byte [0x7c42],0xff     ; a shop overlay is loaded
0000705F  7501 / C3
00007064  2EFF1602A0        call [cs:0xa002]
```

so every pass of every wait loop in a shop — printing a character, sitting in a
menu, waiting for a key — runs the overlay's own `[A002]` routine.  All seven
that exist are ported now (omoypro has none).  The word at `A002` is the first
thing in each overlay image, so `test_shop` reads it back out of the file:

| overlay | ZELRES2 | `[A000]` | `[A002]` | what it drives |
|---|---|---|---|---|
| kingpro | 10 | A004 | **A302** | the blink (A360's 26-step sequence into A37A's three eye maps) and the lip-sync mouth (A3D4) |
| omoypro | 11 | A005 | A004 | nothing: `A004` is a `ret` byte (`C3`) |
| armrpro | 12 | A004 | **A90F** | the smith's eyes (AAD0) / mouth (AB68) and the A9CF frame table |
| bankpro | 13 | A004 | **A728** | the teller's two 5x8 cell maps at `[AD1F]` |
| churpro | 14 | A004 | **A1D7** | the altar candles (A234) and the priest (A27C), three phases each |
| drugpro | 15 | A004 | **A644** | the bubbling pot, 6x6 cells at (104,23), three phases |
| innapro | 16 | A004 | **A22F** | the innkeeper's blink — the town's only use of `KRN_RANDOM` |
| kenjpro | 17 | A027 | **AB47** | the sage's blink (ABFB/ABFD) and the level-up aura (AA47, sequence ABFF) |

(This table used to read `A3A2` for kingpro.  The overlay's first four bytes are
`04 a0 02 a3`, so it is `A302`; `src/shops.c` had it right.)

**The tick model.**  Each hook is a state machine clocked by `[FF50]`, the second
free-running 236.7 Hz counter: it returns until `[FF50]` reaches its own threshold
(4 for kingpro, 2 for armrpro/drugpro/kenjpro, 0x1E for bankpro, 0x20 for churpro,
0x28 for innapro), then zeroes it and takes one step.  Because `idle_poll` runs far
faster than the tick, the thresholds are wall-clock periods, not frame counts.  One
rendered frame is 4*speed = 20 ticks, so `shop_frame` steps the hook **twenty times,
one tick at a time**, before presenting; the animations then run at the original's
rate rather than the port's frame rate.  `port/shop.h` keeps the overlays' own
variables under their original names.

The hooks are gated by flags the shops' own script opcodes set, so those are in
too: kingpro's op 3 (`A092`, arm the blink) / 4 (`A084`, lip-sync on) / 5 (`A08A`,
off) / 0 (`A0E4`, the twelve-frame face), armrpro's op 3 (`A6CB`, back to the
anvil), 5 (`A716`, the repair) and 9 (`A8FD`), bankpro's entry idle (`A063..A08F`:
five passes, each a '.' of A98B and the idle up to 0x3F ticks, before the greeting, then off) and its A82F/A839 stand-up
and sit-down lists, drugpro's keeper walking in and out (`A708`), innapro's op 2
(`A114`, the keeper turns in) and kenjpro's raise/lower (`A1D1`/`A200`).

**Ground truth.**  Six of the eight shops had never been captured.  Each was
reached under DOSBox by restoring a `.usr` the port wrote with the hero standing
on the shop door's own column and tapping Up (docs/DOSBOX_RECIPE.md §9), then
captured as a burst of forty screenshots about 0.1 s apart.  Every distinct frame
of every cycle in those bursts is now a `make verify` box, thirty in all, and all
of them are pixel-exact:

* **armrpro.**  `shop_armour.png`, captured for milestone (d), turns out to have
  caught the smith **mid-blink**: the two cells at (128,79) are `AAD0`'s fourth
  pair (0x53,0x54), not the (0x50,0x51) the portrait map has there.  Nobody had
  noticed because the old "armour shop portrait" box stops at y 74.
  `shop_armour2.png` is the same screen 0.3 s later with his eyes open.  Measured
  blink period over five blinks: **1.00-1.01 s**; `A90F` predicts 4 phases x 0x1E
  steps x 2 ticks = 240 ticks = 1.014 s, one quarter of it shut.  The whole
  playfield matches in both phases.
* **churpro** (`shop_church*.png`, Muralla column 59): three phases, measured
  0.40-0.41 s a cycle against `A1D7`'s 3 x 0x20 = 96 ticks = 0.406 s.
* **drugpro** (`shop_drug*.png`, column 111): three phases, whole playfield 100%
  in each.  Phase 0 is the portrait's own cells, which is why `A5E4`'s map has
  `A69C`'s first row in it.
* **bankpro** (`shop_bank*.png`, column 138): both frames of the entry idle *and*
  the third and fourth frames of the `A82F` stand-up, which is what pins the
  entry loop's length (five passes of a '.' and the idle to 0x3F ticks, after the A989 clear) and the list's 0x28-tick step.
* **innapro** (`shop_inn*.png`, Satono column 128) and **kenjpro**
  (`shop_sage*.png`, Muralla column 172): both blink cells.
* **kingpro** (`shop_king*.png`, Felishika column 52): both mouth cells and all
  three eye maps.  Mouth toggle measured 0.10 s against 6 steps x 4 ticks =
  0.101 s.  The blink and the mouth are independent counters, so the port's frame
  27 carries the capture's mouth-shut with the *next* eye map and frame 28 the
  other way round; the two pairs of boxes are crossed on purpose.

innapro's blink and kingpro's blink-restart use `KRN_RANDOM`, whose original is
`[FF1B]`-fed (`svc_random` 0x0918) and the port's is an LCG, so the *sequence*
cannot match — both cells do, and that is all the hook decides.

## The MP73 entry column: a cave record's row is not the hero's map row

`boss_paguro.png`'s one unexplained band, screen x 48-63, was the boss room's left
wall and the corner where it meets the floor; everything above row 38 there is a
uniform wall texture, which is why the mismatch showed nowhere else.  It was never
a camera clamp and never `69CB` either: it was one map column of *hero*, and the
column was wrong because **the port read a cave record's row as the hero's map
row**.  It is not.

Two different routines put the hero on a map, and they scale the row differently:

| way in | `[82]` scroll_row | `[84]` hero screen row | hero's map row |
|---|---|---|---|
| a **door** (fight.bin `7DC1`: `mov al,[0x9f1c] / inc al / sub al,[0xc016]`) | `dest_row + 1 - [C016]` | `[C016]` (`7D2D`) | `dest_row + 1` |
| a **cave record** (town.bin `7005`: `lodsb / sub al,0xa`) | `row - 10` | `[C016]` (`7D2D`) | `row - 10 + row_bias` |

`goto_cavern` hard-codes the 10; `7D2D` (`mov al,[0xc016] / mov [0x84],al /
mov [0x9f00],al`) does not.  So a cave record's row is the hero's map row only on
a map whose `[C016]` row_bias *is* 10 — which every cavern proper is.  **Every
boss room is 12** (MPA0 is 13), and the one cave record in the game that names a
boss room is Llama Town's `(27,13)` for MP73: `13 - 10 + 12 = 15`, which is the
room's floor.  The real game never drops him at all.

The port used to place him at row 13, two rows above the floor, let gravity take
him, and hand him `69CB`'s extra step in his facing on the first frame of the
fall — so he ended at (28,15) with `scroll_col` 12 where the capture has (27,15)
and `scroll_col` 11.  `shell_enter_cavern` now takes a `from_cave_record` flag and
does `row - 10 + row_bias` for the town's own `[C00B]` table; the door path (which
was already right) is untouched.  `make verify` enters MP73 the way the capture
was made — restore into Llama Town at column 222, tap Up — and the six boxes
(the wall, the corner, the floor wall to wall, left of Paguro, right of him and
the HUD name box) are all 100% from that path, with the whole playfield at 99.7%
(the remaining 104 px is the boss's own animation phase).  `test_playthrough`
asserts the record, the row_bias and the cell it lands on.

The port's `gravity()` is faithful to 69CB as it stands (`mov al,[0xff3d]` /
`mov byte [0xff3d],0x7f` / `test al,0xff` / `jnz 69E6`, else `jmp 67C6`), and the
entry really does set `[FF3D]` to 0 at `7E5B` — the extra step was right, it was
the hero who should not have been falling.

## Corrections found while walking cavern 1 (issue #28)

Each of these was checked against `ndisasm` of the extracted overlay before it was
written down; the addresses are the ones to look at.

**`port/physics.c` — `hero_on_fixture` (fight.bin `82B4`) was one column out.**
This is the bug that lost every ride on a patrolling platform, and with it the
whole Muralla→door-5 lap.

```
000082C0  A08400            mov al,[0x84]          ; hero_scr_row
000082C3  02068200          add al,[0x82]          ; + scroll_row
000082C7  0403              add al,0x3             ; the row under his feet
000082C9  243F              and al,0x3f
000082CB  8A6402            mov ah,[si+0x2]
000082CE  80E43F            and ah,0x3f            ; the platform's row
000082D1  3AC4              cmp al,ah
000082D3  F9 / 7401 / C3                           ; different row -> not carried
000082D7  8B04 / 25FF3F     mov ax,[si] / and ax,0x3fff
000082DC  E81900            call 0x82f8            ; BX = its ring column,
                                                   ; AX = 0x21 - that, CF = off screen
000082E2  8A168300          mov dl,[0x83]
000082E6  80C204            add dl,0x4             ; *his* ring column
000082E9  B90300            mov cx,0x3
000082EC  3AD0              cmp dl,al              ; dl, dl+1, dl+2 vs 0x21 - fixcol
000082EE  F8 / 7501 / C3                           ; a match -> CARRIED
000082F2  FEC2 / E2F6       inc dl / loop 0x82ec
000082F6  F9 / C3                                  ; no match -> not carried
```

Written the long way round, but with `6FF9` holding `[83]` at `0x0C` on every
frame outside a boss room — and no boss room carries a C fixture — `DL` is 0x10
and the three matches are platform ring columns 0x11, 0x10 and 0x0F.  Those are
exactly the three positions in which one of the platform's three cells is ring
column `[83]+5`, which is the cell `6D6E + 0x6D` tests for ground under his body
column.  In map terms: **carried ⟺ `hero_map_col + 1` is one of `f->col ..
f->col+2`** — the carry window and the ground window are the same window.

The port had `rc <= hc <= rc+2`, i.e. `f->col <= hero_map_col <= f->col+2`: one
column to the left.  A platform moving right therefore stopped carrying the hero
one column *before* it stopped holding him up, and carried him one column *past*
the point where it still did — so a ride ran him off the leading end.  Nothing in
`make verify` could see it (no capture rides a platform), and it is why the
navigator's fixture edges looked unrepeatable and the "phase" theory looked right.
`test_physics.c`'s "fixtures" case now pins both ends of the window: standing on
the platform's leftmost cell he must be carried, and a platform whose cells stop
short of his support cell must not drag him.

**`port/nav.c` — `step_walks_off` and `hero_carried` had the same off-by-one.**
Not the original's code (nav.c is the autopilot, not a port of anything), but the
same mistake about which cell holds the hero up: both read his own map column
where the engine reads map column + 1.  For a rightward step that made the guard
test the cell he was *standing* on, which always has ground under it, so it never
fired — and MP10's row-0 floor, which ends at column 117 where the fix[5]
platform takes over, dropped him through the ring wrap on every lap.  The guard
now tests `map column + 1 ± 1`, and it lets a *moving* platform count from where
it will be after this frame's 81AE move rather than where it is, because
`fixtures_draw` runs at the top of `frame()` and `nav_step` is called below it
from `present`.

**`port/physics.c` — `scroll_right` (fight.bin `68A0`) was one column out.**

```
000068A0  FF068000          inc word [0x80]        ; [80] first
000068A4  A18000            mov ax,[0x80]
000068A7  052300            add ax,0x23            ; ... then the new column
...
000068C8  BF23E0            mov di,0xE023          ; into ring column 0x23
```

The port bumped `scroll_col` *after* fetching `scroll_col + 0x23`, so ring column
0x23 got the map column one to the west; every later scroll shifts that column
inwards, so the whole ring ends up one column behind `[80]`.  `scroll_left`
(`66F8`) was already right — it does `dec word [0x80]` first too.  Nothing in
`make verify` could see it (every capture is taken before the map has scrolled,
and the renderer reads the same ring), but it made the hero's collisions read the
cell west of the one `game_hero_map_col` reports, which is why the navigator's
graph and the live physics disagreed all over MP10.  Fixed, with
`test_physics.c`'s "scroll ring" case as the guard.

**`[FF2A]` is not the parallax phase.**  town.bin `6157`:

```
00006157  A08000            mov al,[0x80]
0000615C  D1E0 D1E0 D1E0    shl ax,1 x3            ; scroll_col * 8
00006162  0517C0            add ax,0xC017
00006165  A32AFF            mov [0xff2a],ax
```

and it moves by `±8` at `67DC`/`6856` exactly when `[80]` moves.  So `[FF2A]` is
the running pointer to the leftmost visible column of the town's tile stream
(8 bytes per column, `C017` is the stream's base), it is re-derived from `[80]`
every time a map is set up, and it can never diverge from `scroll_col`.  It is
used as a *pointer* — `add bx,[0xff2a]` at 6264/6305/6790/6803/6987 — never as a
pixel offset.

**The parallax phase *does* diverge, and it is not `scroll_col`.**  The three
backdrop strips are rotated in place in video memory by the gtmcga vectors
`GT_SCROLL_FAR_*` / `GT_SCROLL_NEAR_*` (`3677`/`36F1`, `3628`/`36A4`), 4 / 8 / 16 px
per scrolling step.  There is no counter behind them: the phase is however many
steps have been rotated since the *backdrop painter* last drew them, so it starts
at **0** whenever a map is set up.  That is the same as `scroll_col * step` for a
hero who walked in from the left edge — which is every capture the port had — and
different after an F7 restore into a town that is already scrolled.  Measured:
restoring into Helada Town at column 86 (`scroll_col` 69), the port's strips were
52 / 104 / 96 px ahead of the original's, i.e. exactly `scroll_col * {4,8,16}`
mod 112, and the real phase was 0.  `Town.back_steps` now carries the count and
`town_render` uses it; `--town-scr`, which exists to reproduce a *walked-to*
capture, sets it to `scroll_col`.  Three of the new `make verify` boxes are the
strips of a restored town.

**The `[E6]` boss-room walk-in (fight.bin `61A8`/`61BE`/`61DB`) is in.**  MP90
(system map `0x1D`) is the one level whose record has bit 6.  The main loop puts
the camera at `scroll_col = 0x29` with `hero_scr_col = 5`, refills the ring and
hands the frame to the boss overlay, which walks Alguien's intro and clears
`[E6]` (`boss_mao1` `A36A`); the loop then loads system map `0x1E` (MPA0) and
places the hero at `(0x18,0x0D)` for the last fight.  `game_boss_room_intro()`,
`shell_frame`'s hand-off and `test_boss.c`'s "[E6] room" case cover all three
steps; before this the port set `[E6]` and then simply ran the ordinary `7C6E`
walk-in and never loaded MPA0.

**The navigator's node model** (not the original's, but worth recording).  A node
is a cell; the state the survey probed from is not.  Four things that made an
edge unrepeatable in a live run are now handled: the hero must be facing the way
`game_place` left the probe (6824 spends a frame turning, and 65C5 only mounts a
ladder on the side he faces), he must not be inside 6B41's two-frame post-fall
crouch (a crouch swallows the step), the walks-off guard must not veto a move the
probe *measured* as a drop, and an edge the live run fails to reproduce three
times is dropped.  What is still missing is a patrolling platform's phase.

## Corrections found while walking cavern 2 (issue #28)

Two more navigator bugs, both of them the same shape as the cavern-1 ones: an
executable-by-construction graph that the *executor* could not reproduce.  They
are `port/nav.c` only — the engine is right in both cases.

**Walking across a moving platform outruns it.**  `nav_step`'s "riding a
patrolling platform" clause stepped the hero in the platform's own direction as
soon as its trailing cell reached `bc - 1` — one column early.  He then kept
stepping, a column a frame, while the half-speed platform moved a column every
*other* frame, so he walked off its **leading** end.  The survey cannot catch this
on its own: it probes every column the platform can reach with the platform under
that column, so all eleven columns of MP20's row-57 gap (62..72, fix[5]) are
perfectly good nodes with ordinary walk edges between them, and the field is happy
to walk straight across.  Two changes: the trailing guard now fires at `f->col ==
bc`, and while he is carried with nothing but gap on either side the hook stands
still and lets the platform do the work — which is what a player does.  Both are
suspended the moment there *is* ground of his own within a step, so stepping off
at the far end is still the planner's decision.

**`edge_ready` refused the step off a platform because the platform had turned
round.**  A fixture edge remembers the direction the probe had the mover going,
and rightly so for a ride: the macro was run with it moving that way.  But it also
gated the step **off** the platform onto solid ground, and a patrolling platform
reverses exactly at the far end of its patrol — which is where that step is.  The
hero rode MP20's fix[5] to column 70, the platform turned, every outgoing edge
went not-ready in the same frame, and the trailing guard dragged him back across
the gap; he did that for ever.  `edge_ready` now ignores the direction bit when
the node the edge lands on is held up by the map itself (`grid[ncol+1][nrow+3]`
not passable): the platform only has to be under him for the first frame.

With both in, MP20's gap crosses in **29 frames** and the whole Satono -> Key at
(149,44) leg walks in about 1200.

**`shell_enter_cavern` read a cave record's row as the hero's map row.**  See "The
MP73 entry column" above: town.bin `7005` hard-codes the 10 that fight.bin `7D2D`
does not.

## The sentry at Bosque's gate, and the Hero's Crest

Cavern 3's gate is not a locked door: it is a man.  bsmp's NPC 0 stands at
**Bosque's column 9**, one column in front of the column-7 door whose `dest` 9
is cave record 1, MP31 at (149,14) — the only way into MP31's half of the map
that does not come out of MP3D.  Fresh he is `flags 0xC0`: `6890` makes bit 6
solid, so `walk_left` simply refuses, and `6288`'s `flags & 0xC0` refuses to
talk to him with Space.  What answers instead is his `script 11` —

> Hold on there!  Do you have the Hero's Crest?

— whose `0x81` opcode opens `74D3`'s Yes/No box and runs script 12 for Yes
("Don't lie, it won't do any good.  Get out of here!") or 13 for No ("You
cannot pass here without the Hero's Crest.  My orders are from the Spirits
themselves!").  Neither answer moves him: the *answer* is a story flag.
bsmp's `[C015]` list is one record —

```
if page[12] & 08:  [CCFA] = 80   [CCFB] = 0E
```

— the `flags` and `script` bytes of that same NPC record.  With the flag set he
is `flags 0x80` (bit 6 gone: he stops blocking, and `62ED`'s auto-talk picks him
up instead) on **script 14**, "Hold on there!  You have the Hero's Crest, I see.
You may pass."  Bosque's other villagers say exactly this in advance — script 8
("The sentry ... told him not to allow anyone to pass unless they bear the
Hero's Crest"), script 5 ("Jashiin ordering his underlings to hide the crest in
the trunk of the biggest tree") and script 2, which explains what the crest is.

**The tree is MP30 (166,54)**, and finding it needed the item-state table fixed
first (below).  It is item state **0x10** — `8E32`, a *breakable*: it does
nothing at all until `hit` bit 5 says the blade has landed on it, then plays
sfx 0x12, sets `type |= 0x60`, marks `link` bit 0 and runs four phases of
animation, at the end of which it becomes whatever `next` (+9) names.  Here that
is `0x1D`, the **Hero's Crest** (`907F`: `mov byte [0x9c],0xff`), and the record
carries the event pair `+B/+D` = `{0x12, 0x08}`, so `914C` sets `page[12] |= 8`
as the crest is taken.  That is the sentry's flag, and it is the only thing in
the game that sets it.

Route 2 now walks the whole of it.  MP30 and MP31 are one maze in two halves —
nine of their doors are pairs at identical coordinates, and getting from one
side of either map to the other means going through the other map — and only
MP30 **(113,7)** reaches the tree's ledge, four doors from where MP20's (205,47)
lets you in:

> MP30 (20,7) → (19,49) → MP31 (18,50) → (47,14) → MP30 (46,15) → up the
> column-58 shaft and out onto the row-7 gallery → (88,6) → MP31 (87,7) →
> (114,6) → MP30 (113,7) → the tree at (166,54)

and three doors back out:

> (153,43) → MP31 (152,44) → (186,46) → MP30 (185,47) → east round the ring to
> the column-6 elevator, up it and the column-5 ladder, west round the ring
> again → (185,18) → **Bosque, column 142**

— then the smith, then west past the sentry to his own door.  `test_town.c`'s
"sentry" case asserts the whole gate (solid at flags 0xC0 on script 11, the
hero stopped east of column 9; flags 0x80 on script 14 with `page[12] & 8`, and
the hero walking straight past), and `test_playthrough.c` asserts the tree's
record and that only (113,7) reaches it.

## The level-16 start record: why it stays

Route 2 begins from a made-up character (level 16, 800 LIFE, the Knight's sword
and the Honor shield, 20 000 gold).  That is not a shortcut the autopilot could
walk round with more patience — **the record cannot exist this early in the
game at all**:

* A level is bought from a sage, and kenj's `A2AC` caps each sage by town:
  `{3, 6, 9, 11, 13, 15, 18, 0xFF}` for Muralla, Satono, Bosque, Helada, Tumba,
  Dorado, Llama, Pureza/Esco.  The two sages route 2 can reach stop at **level 6**
  (Satono) and **level 9** (Bosque, and only once cavern 3 has been walked).
  Level 16 needs **Llama Town's** sage, four caverns further on.
* The grind is out of reach as well, and route 1 measures the rate: its `P_FARM`
  on MP10's entrance shelf earns **500 EXP and 51 gold in 133 256 frames** — 267
  frames an EXP point, 2 613 frames a gold piece — and a frame is 84.5 ms (20
  ticks of 236.7 Hz), so that single step is already three hours of play.
  `A28C`'s `EXP_NEXT` wants 3 370 EXP to walk level 1 up to level 6 (~21 hours of
  play), 220 370 to reach level 16 (~57 days), and the 20 000 gold is another
  ~51 days on top.
* And level 6 is not enough anyway.  Run with the best character Satono can
  legitimately produce — level 6, 320 LIFE (`A380`'s table), the best sword and
  shield its smith stocks — Garland walks cavern 1, cavern 2's descent and the
  MP2D door, and then **dies to Pulpo**.

So the record stays; the arithmetic is in `test_playthrough.c` beside it.

## Corrections found while walking caverns 2 and 3 (issue #28)

One engine bug and six navigator ones.  As before, every claim about the
original was checked against `ndisasm` of the extracted overlay first.

**`8074`'s head-room test is not `8024`'s, and the port ran the down test both
ways.**  Going *down*, `8024` wants the three cells one row below the platform
empty and the single cell one row below and one column *left* free of sprites:

```
00008024  52 / E8E100 (8109) / 5A / 8BDE          bx = the fixture's ring cell
0000802B  83C623            add si,byte +0x23     ; row+1, col-1
00008031  F60480            test byte [si],0x80
00008038  B90300 / 803B: 46 / F604FF              ; three cells at row+1
```

Going *up*, `8074` has its own copy at `80A9`, and it tests **two rows**:

```
000080A9  83EE24            sub si,byte +0x24     ; row-1
000080B1  83EE24            sub si,byte +0x24     ; row-2
000080B7  B90300            mov cx,0x3
000080BA  F60480            test byte [si],0x80   ; row-2, three cells: no sprite
000080C0  F607FF            test byte [bx],0xff   ; row-1, three cells: empty
000080C6  46 / 43 / E2F0
```

so a rising platform ignored a sprite over its head and stalled on one beside its
feet.  `test_physics.c`'s "fixtures" case now pins both.

**An elevator is not a platform: it only moves while the hero rides it.**  The
survey makes a node of every position a fixture can reach and gates the edges on
the fixture being there, and `edge_ready` waits for it — which is exactly right
for a patrolling platform (it comes round) and exactly wrong for a fixture-A
elevator (`7FDC`/`8074` move it only under "down"/"up" from a hero standing on
it).  `nav.c` now tells them apart (`fixture_self_moving`: kind 1 gates sink on
their own, kind 2 patrol, kind 0 do not), which does two things.  `hero_carried`
stops treating a parked elevator as "the world is moving under him", and — the
one that mattered — `edge_ok`'s "a step that ends lower is a measured drop"
exception applies to elevator edges again, so the hero can step **off** an
elevator onto the ledge below it.  MP20's ride down the column-157 shaft ends in
exactly such a step, and the walks-off guard had refused it for ever.

The same distinction is what makes MP20's shape legible.  The old graph believed
fix[4] could be anywhere in its shaft, so the row-42 pocket looked bridged to the
row-36 corridor and `test_playthrough` asserted the boss door was reachable from
Satono's right edge.  It never was: the elevator sits at row 39 and only a hero
already on the corridor can take it down.  That assertion now reads the other
way round, with the true entrance beside it.

**A platform standing on one of its own limits is never going the way that would
take it past.**  `8244` reverses only when the column it has just *moved to*
equals the limit for its direction (`82A6 sub bx,ax / jz 82AB`, then `82AB xor
byte [si+2],0x80 / or byte [si+2],0x40`), so a platform on `lim_l` has just
flipped to moving right and one on `lim_r` to moving left; the other two
combinations never occur.  `probe_place_fixture` clamps its placement to the
limits and used to keep whichever direction it was asked for, and in those two
states the probe's mover walks the platform straight past the limit and off down
the ring — `82AB` never fires again.  The edges that come back promise rides the
live platform will never give, and they are *cheap*, so the planner prefers them:
Garland spent whole frame budgets pacing MP20's fix[7] at columns 114-121,
because the only two edges out of (114,36) that improved his distance were "ride
west from `lim_l`" and the live platform, having just turned, carried him east
every time.  The probe now takes the direction the live platform really has.

**An edge is gated on a fixture only if it actually crosses it.**
`probe_fixture_for` also brings a patrolling platform *alongside* a ledge node,
so that the step onto it exists at all — but that put the fixture on every other
edge of that ledge as well, plain walks along solid rock included, and
`edge_ready` then made them wait for the platform to come round to the column the
probe happened to put it at.  MP20's east lip at (123,36) has ten such edges and
all ten were refused for sixteen frames in every eighteen.  `run_macro` now
watches whether the probe's hero ever stood over a cell the fixture can occupy
and marks the edge `NAV_FIXFREE` when he did not.  Testing the *ends* of the edge
is not enough: MP10's (57,50) walks west off solid rock, clean over twenty-four
columns of fix[3]'s gap, and lands on solid rock at (52,56).

**A probe must not stop the frame the hero walks off a ledge.**  `game_step` runs
`gravity` *before* `hero_input` (6F9B), so on the frame a walk carries him off the
end of something he is still `V_GROUND` — the fall starts next frame.  `nav.c`'s
`settled()` trusted `vstate` alone, so the survey recorded edges that land in
mid-air, and the executor's own walks-off guard then refused the last step of
them for ever.  `settled()` now asks the engine (`game_hero_has_floor`, a const
wrapper on `695A`'s `floor_under_hero`), which also brings in `6B76`'s one-cell-gap
walk-over and the sprite he may be standing on.

**The facing is part of the move, so the survey now probes both.**  `6824` spends
the first frame of a move in the wrong facing turning the hero round instead of
moving him, and on a full-speed platform a frame is a column.  MP20's fix[7]
reaches the east lip at (123,36) for exactly the two frames `8244` leaves it on
its own `lim_r` — the frame it arrives and the paused frame `82AB`'s bit 6 buys —
and only a hero *already facing left* can use them.  Probed facing right there is
no edge onto that platform at all.  `build_graph` now surveys every node in both
facings (the leftward macros only: a rightward move from a left-facing hero is
the same move with a wasted turn in front of it), `eface` remembers which, and
the executor turns him the way the probe had him instead of always right.

**`step_walks_off` learned `6B76`'s one-cell-gap walk-over**, which is the rest of
the same rule: a hero in mid-stride keeps his footing over a single empty cell as
long as the cells either side are solid.  MP31's row-7 corridor has one at column
101 and Garland stood in front of it for the whole frame budget.

**And the navigator no longer presses "up" under a door it is not aiming for.**
`7AF6` takes a door on the single frame "up" is pressed on the cell below it,
wherever the press came from — a planned jump, the off-graph recovery, the
anti-stuck shake — and the survey cannot see this at all, because the probe runs
on a private `Map` copy with `on_door` unhooked.  Walking to the crest tree,
Garland jumped on the cell under MP30's (186,46) door and spent the rest of the
step in MP31.  Every emit in `nav_step` now goes through `nemit`, which masks the
up bit on a foreign door cell.

**Two smaller ones in the same pass.**  The gated "wait for the platform" branch
now runs *before* the undirected fallback: MP10's (57,50) has two westward edges
sharing a gate, and for the two frames in every eighty-four when fix[3] is one
column short of its right limit the harmless-looking one — a walk clean over the
gap into the pit at (52,56), which the field cannot leave — reads as ready while
the useful one, a ride, still does not.  And `P_CAV_CELL`'s arrival tolerance is
one cell, not two: two was enough to end MP30's column-58 climb one row above the
row-7 gallery, from which the next door is unreachable.

## Corrections found while porting the cutscenes (issue #30)

Everything below was checked against `ndisasm` of the extracted overlay before
being written down; where a decompilation and the disassembly disagree, the
address is quoted.  This list is the record of what the port found; **every
item on it has since been folded back into `src/opdemo.c`, `src/enddemo.c`,
`src/rokademo.c`, `docs/CUTSCENES.md`, `docs/STATE_PAGE.md`,
`docs/VIDEO_DRIVERS.md` and `tools/grp2png.py`**, so the reference sources and
the docs now say what is below, not what they said when it was written.

**`docs/CUTSCENES.md`**

* §2.1 / §6.3 — `hou.grp`'s geometry is **`4 x (6 x 32)` then `4 x (4 x 24)`**,
  not `4 x (32 x 6)` / `4 x (24 x 4)`.  The sprite table at gdmcga `3617` is
  read as `mov cx,[bx+0x3619]`, i.e. the *word at +2*, so `CL` = byte +2 = rows
  and `CH` = byte +3 = width in plane bytes; every copier (3596, 35B1, 35CC)
  then uses `CH` as the byte width and `CL` as the row count.  Decoded that way
  the four large frames are a clean expanding ball of light, so they are
  radiating orbs, not "128 x 6-px lightning bolts".  (`tools/grp2png.py`'s
  `GD_ART` had the same error; both tables now agree, and
  `tools/compare_gdart.py` diffs all 31 entries.)
* §2.1 — `gd_storm` patches **three** bytes (`4289`, `428A`, `428B` = the whole
  R,G,B of colour 0 of palette record 0), not just `[0x4289]`, and it calls
  `gd_set_palette(0)` **once per record, nine times a pass**, stepping the flash
  index each time.
* §1 — slot `3022` `gd_draw_masked` is **not** "like 3004": the packing is, but
  the blit is a private 8-pass, 13-rows-per-pass interlace confined to the fixed
  288 x 104 picture window at screen (16,16), and it *clears* every part of that
  window the picture does not cover.  That is how the storm demo wipes
  `waku.grp`'s inset between pictures.
* §1 — the `AL` argument of `3002`/`3004` is undocumented: `AL == 0` runs an
  additive OR dissolve **and then** the copy dissolve (16 passes), `AL != 0`
  only the copy one (8).  `301A` forces `AL = 0`.
* §1 — every draw slot packs into a second 64 KB staging segment at `CS+0x3000`
  before blitting; only the `CS+0x2000` scratch is documented.
* §1 — `3024` `gd_picture_box` also writes a 7-byte, colour-`0x02` dithered
  shadow immediately left of the box on every row (`3E1C`).
* §2.3 — the right speaker's **eye** frames are drawn at `BH = 0x33` (x = 204),
  not (200,56); `6C69` is `mov bx,0x3338`.
* §2.3 — the script at `79C6` also contains `0xA0` (at `7C00`) and `0xA2` (at
  `7DE3`), which the documented opcode list does not mention.  Traced through
  `6B2B` they are exact no-ops that still cost one 0x10-tick delay — dead
  lip-sync codes for a talking head this scene never puts up.  (In *enddemo* the
  same engine really does dispatch `0xA0`, `0xB0` and `0xC0`.)
* §2.3 — a `0x8n`/`0x9n` lip-sync byte costs **no** ticks: `6C53`, `6C74`,
  `6CA0` and `6CC1` jump back to the fetch at `6A80`, skipping the
  `wait_ticks(0x10)` at `6A7B` that every other byte pays.
* §2.4 — the three scrollers are three separate routines and the epilogue's
  (`6D04`) is different: its window is `(0,20) 320 x 160` and it flushes
  **0xA0** rows at the end, not 0x78.  The flush count is the window height.
* §4 — enddemo's act 1 is **not** "nine still tableaux, no text".  `6318` is a
  second, five-speaker copy of the narration engine, called seven times
  (`60FD 6142 6172 61FA 622F 62A6 62DB`) — exactly where `src/enddemo.c` writes
  `beat()` — and it plays the script at `6AA8` ("At long last, Jashiin was
  destroyed …").  Its metric tables are at `807D` / `80DD`.
* §4 — the credits opcode `FB` takes **row then column** (`679E` stores `AL`
  into `[6968]` = row and `AH` into `[6967]` = column), not "c r".
* §5 — `[FF26]` is the music driver's "score finished" flag, not the Return key:
  `A371` waits for the *fanfare to end* and then stops the score.  There is no
  keypress wait in the Tear cutscene.
* §5 — there are **ten** hero frame maps at `A435`, not nine (`A435 + 10*9 =
  A48F`, which is `wait_frame`'s first instruction; frame 9 is the "sword fully
  raised" pose `[E7]` is left on at `A0C8`, and it uses cell 0x35, the last cell
  in `dman.grp`).
* §5 — `[3024] GF_DRAW_SWORD` does **not** draw `itemp.grp`: it draws one of
  three 96-byte 2-bpp pictures embedded in `gfmcga.bin` at `4A31` / `4A91` /
  `4AF1`, chosen through the six-entry pointer table at `4A25`.  `[3022]`'s
  blit is fully opaque — there is no mask.
* §8 — three of the four "not decoded" items are now decoded: `gd_tile_map`'s
  tile arithmetic (`tile n` = one byte x 8 rows at `(n/40, n%40)` of the 40 x 40
  bank, assembled into a 34 x 200 three-plane picture in the scratch),
  `gd_draw_ornament_row`, and `gd_fx_sand`'s three tables (`3C16` the mode pair,
  `3A5F` twenty-four 8-byte patterns, `3B1F` the 196-byte border script and
  `3BE3` the 51-byte inward spiral).  The tails of `himp.grp` and `seip.grp` are
  identified too: they are enddemo's own `0x8n` / `0xBn` lip-sync banks
  (7 x 24 frames of 504 bytes and 9 x 24 / 10 x 24 frames of 648 / 720 bytes at
  `arena:98C0` and `arena:A7F0`).  Both `GD_ART` tables now carry them, so
  `--gd-art himp.grp` / `seip.grp` render the lip-sync frames too.

**`src/opdemo.c`** — the call order, resources, palette records and tick counts
are all right; the arguments are not.  `BH`/`BL` are transposed in ten calls
(`6681 66A1 66C6 6776 680F 6822 682D 6840 688D 68C5 68D0 68E3`; e.g. `680F` is
`mov bx,0x0A15`, so `BH = 0x0A`), the two `GD_FACE_EYES` calls at `618B`/`619F`
load `AL` directly and so are frames **2 and 3**, not 1 and 2, `6255`/`6280`
unpack from `CS:B000` / `CS:A000` (not the arena), `scroll_block` is flattened
into one routine (see §2.4 above), the `0x8n`/`0x9n` wait is wrong (see §2.3),
and `6E0F`'s demon-face assembly is wrong in three ways: the writer at `6E4F`
**swaps** the two source planes into the destination, the mouth goes into planes
0 **and** 1 (not plane 0 only), and it comes from `arena:9C40` — mouth frame
**1**, not frame 0.

**`src/enddemo.c`** — `beat()` is `play_narration()` (above), and `BH`/`BL` are
transposed in four calls (`613D 616D 6855 688C`).

**`src/rokademo.c`** — nine frame maps instead of ten, `[FF26]` described as the
Return key, `if (++tears > 9)` where `A041` is `cmp ..,9 / jc`, i.e. `>= 9`, and
the `[3022]` header comment claims a mask.

**`docs/STATE_PAGE.md`** — `[A0]` (Tears of Esmesanti collected, 0..9) is not
documented at all, and the `[FF75]` table stops at `0x19`: the Tear cutscene
uses `0x1A` (footstep), `0x1B` (flash) and `0x1C` (flight sparkle).

**`docs/VIDEO_DRIVERS.md`** — the `[203E]` Tear row is marked "uncertain" with
eight x4 values; it is nine (`A3D3`: 0F 3D 15 37 1B 31 21 2B 26) and the ninth
uses `AL = 1`, a different picture.

**`docs/screenshots/intro_art.png`** — this contact sheet cannot be matched
pixel for pixel by either decoder: an exhaustive search of every one of the 31
resources and each of their sub-images, at scale 1 and 2, over every position in
the 640 x 480 image finds no exact placement.  It appears to have been assembled
by hand from renders that are not reproducible from the current `GD_ART`
geometry, so `make verify` checks the C decoder against **its generator**
(`tools/grp2png.py`) over all 31 resources instead, and against the five DOSBox
intro captures over the whole screen.

## Doc corrections found while finishing issue #28

Everything below is outside `port/` and has **not** been edited; each was checked
against `ndisasm` of the extracted overlay or against the map images themselves
before being written down.

**`docs/FIGHT.md` §8, the item-state list** — five of the fifteen entries are
wrong, and two of them matter a great deal.  The table is at `8E14` and reads,
in the extracted overlay (`ZELRES2/000_data.bin`, base `0x6000`):

```
8E14: 32 8e 8d 8e e9 8e f6 8e ab 8f ab 8f e8 8f f8 8f 08 90 1c 90 9d 90 ab 8f 3c 90 7f 90 90 90
```

* **0 is not a "corpse fade"**: `8E32` is a **breakable**.  It does nothing until
  `[si+5] & 0x20` says the blade has marked it (`6F8D` sets bit 6, `8DB9` turns
  that into bit 5 for one frame), then plays sfx 0x12, clears the top of `type`
  and ORs `0x60` into it, sets `link` bit 0 and runs `8E54`'s four-phase
  animation, at the end of which `8E69` makes it whatever `next` (+9) names — or,
  when `next` is 0, calls `914C`, which is where the record's `+B/+D` story flag
  goes into the page.  MP30's crest tree at (166,54) is one.
* **1 is not a bare "touch trigger"**: `8E8D` is the same breakable, opened by
  the hero walking into it instead (`8E93` compares the object's row less three
  against `[FF35]`, then his ring column `[83]+3` over three columns).
* **4-5 are not "coins (1/10/100 gold)"**: `8FC0` reads `type & 0x0F` — 4 gives
  1 gold, 5 gives 10, and **anything else gives 100**.  State **0x1B** shares the
  same handler (its table entry is `8FAB`), so 0x1B is a hundred-gold coin.
* **"A/B shoes" is half right**: `0x1A` is `909D`, which reads an item id out of
  the `90CA` table by cavern (`[C012] - 4`, three bytes a row: cavern 4 → 4,
  5 → 2, 6 → 3) and drops it into the first free `[A1..A5]` slot at `90B8`.
  `0x1B` is the coin above.
* **"D boss chest with message, E Hero's Crest" is one out**: `0x1C` (`903C`) is
  the chest with a message from the map's own `[C017]` table, **`0x1D` (`907F`)
  is the Hero's Crest** (`mov byte [0x9c],0xff`, then `914C`), and `0x1E`
  (`9090`) is key item **1** through the same `90B8`.

The port had 0 as an eight-frame corpse fade, which removed every breakable in
the game on sight — and with it fired the story flag the record carries, so
Garland was handed the Hero's Crest for walking past MP30's tree.  It also had
the crest at 0x1E and a pair of boots at 0x1B.  All five are fixed in
`port/enemy.c` and asserted in `test_combat.c`'s "items" case.

**`docs/FIGHT.md` §5, fixture A** — nothing records that `7FDC` ("down") and
`8074` ("up") do not run the same clearance test.  Down is `8024`: three cells
one row below empty, one cell one row below and one column left free of sprites.
Up has its own copy at `80A9`: three cells one row above empty **and three cells
two rows above free of sprites**.  The port ran the down test in both directions
for four sprints; see "Corrections found while walking caverns 2 and 3" above.

**`docs/FIGHT.md` §5, fixture C** — worth adding that `82A6`/`82AB` reverse a
patrolling platform only when the column it has just *moved to* equals the limit
for its direction, so a platform sitting on its own `lim_l` is always one that has
just flipped to moving right (and is paused for a frame by `82AB`'s bit 6), and
one on `lim_r` to moving left.  The other two combinations never occur, and code
that assumes they can — the navigator's survey did — walks the platform straight
past its limit and off down the ring.

**`docs/FIGHT.md` §"Cavern layout, and the post-boss reward"** — the caveat
("either that field is not a ring row, or the reward is collected some other way.
Unresolved.") is now resolved and should be replaced.  `72F1`'s third poke *is* a
ring row, and putting the reward out of reach is its whole purpose: the room's own
`[C00C]` list, keyed on the story-flag byte `72F1`'s last poke sets, gives the same
object list back at the `.mdt` image's own row — on the floor — the next time the
map is loaded, in a room whose level record has lost its bit 7 and whose door list
has grown a second, ordinary door.  The boss room is entered twice.  Full write-up
in "What 72F1's third poke is for" above; the flag bytes are `[00]`, `[08]`, `[10]`,
`[18]`, `[20]`, `[28]`, `[30]`, `[32]`, `[47]`, one per boss room.

**`docs/FIGHT.md`, same bullet** — "left through the door `72F1` creates on the
hero's column, which lands on a shelf nothing else reaches" is right as far as it
goes, but the shelf's *other* door is the way back in for the Key: MP10 (141,32),
MP20 (190,47), MP31 (174,4).  And the Key each room hands back is the one the next
locked door wants — MP10 (128,32) into Satono, MP20 (205,47) into MP30, MP31
(188,20) — which is the chain the whole first third of the game is built on.

**`src/fight.c` `0x72F1`** — "mp1d's poke list also writes 0xFFFF to the player
page `[00]`/`[01]`" reads as a curiosity; it is the boss-defeated story flag, every
boss room has one, and `6BFC` keys the room's own patch list off it.

**`docs/STATE_PAGE.md`** — the page table starts at `[49]` ("Player record
(BASE:0049-00E8)") and `[00]..[48]` are not described at all.  They are the
**story-flag array**: written by door records (`7B25` from `+9/+B`, and `7E39`
when a key opens a locked door), by item pickups (`914C`, from the C010 record's
`+B/+D`) and by `72F1`'s poke list; read by every map's `[C00C]` patch list
(`6BFC`) and by door `flag_ptr`s.  A worked example is MP10's list, where
`page[03] & 80` rewrites door 0's letter byte to `81` and `page[03] & 40` does the
same for door 3 — which is how a locked door stays unlocked once a key has opened
it.

**`src/fight.c` has no decompilation of `82B4`** (the "is the hero riding this C
fixture" test that `8271`/`828C` call).  It is worth adding, because it is written
in a way that is easy to get wrong — see the correction above — and the port had it
a column out for four sprints.

**`src/shops.c` `kenj_ritual_lower` @`A200`** — the comment says the frames are
`{2,1}`.  The routine is `mov si,0xa1fe / mov al,[si] / dec si`, and `A1FD..A1FF`
hold `00 01 02`, so it plays **`{1,0}`** — frame 1 then frame 0, the reverse of
`A1D1`'s `{0,1,2}` minus the top of the arc.

**`docs/TOWN.md` §3, the per-map table** — bsmp's cave entries read
`(185,19,0,MP31) (149,14,1,MP3D)`.  The second record's map byte is the same
system map as the first pair's partner, i.e. **MP31** (system map 6), not MP3D
(system map 7): map 6's door at (149,13) is the one whose destination is Bosque
column 7, and MP3D is only reachable from map 6's (174,4) and (188,20).  Either
that cell or `docs/RESOURCES.md`'s "6 MP3D" naming is wrong; the door lists in the
`.mdt`s are the authority.

**`docs/TOWN.md` §3 and `docs/ARCHITECTURE.md`** — nothing anywhere records that a
`[C00B]` cave record's row is **not** the hero's map row.  town.bin `7005` is
`lodsb / sub al,0xa`, a hard-coded 10, while fight.bin `7D2D` sets the hero's
screen row from the map's own `[C016]` row_bias; the hero's map row is therefore
`row - 10 + row_bias`.  It only ever matters for Llama Town's `(27,13)` record for
MP73, the one cave record that names a boss room (row_bias 12, so he lands at row
15), but it is worth a line in the `[C00B]` description — see "The MP73 entry
column" above.

**`docs/DOSBOX_RECIPE.md` §8 and §9.1** — the screenshot table and the "that is
how ... were captured" list should gain `cavern7.png` (MP70 "Cavern of Caliente",
from a Llama Town save at column 8, tap Up) and `cavern8b.png` (MP81 "Cavern of
Milagro", from an Esco village save at column 205, tap Up).  Both were taken with
the §9 restore timeline plus `44:+Up 44.3:-Up 47:+Up 47.3:-Up` and captured at
53 s.  Worth adding to §9.1's gotchas: **cavern 7 is the heat cavern**, so `704F`
puts "It's too hot !!" over the top of the playfield every 64 frames for 32 of
them — take the capture in one of the gaps, or the message box covers the
tileset.

**`docs/DOSBOX_RECIPE.md` needs a §9.3, "reaching a shop"** — the same `.usr`
restore that reaches a cavern reaches any shop: write the save with the hero on
the shop door's own column (`port/zeliard --town N --town-col C --save NAME`),
restore it with F7, and tap **Up**.  The doors are in docs/TOWN.md §3's table;
Felishika 52 is the king, Muralla 59 the church, 111 the drug shop, 138 the bank,
172 the sage, Satono 128 the inn.  `shop_church*.png`, `shop_drug*.png`,
`shop_bank*.png`, `shop_inn*.png`, `shop_sage*.png` and `shop_king*.png` were all
taken that way with
`KEYS="6:Return 9:Return 16:Return 20:F7 21.5:y 23:+Down 23.2:-Down 24:+space 24.2:-space 25:+Return 25.2:-Return 30:+Up 30.3:-Up"`
and forty captures 0.05 s apart from 33 s (the harness stretches those to about
0.1 s of real time each, which is fine — read the real spacing off the file
mtimes).  `shop_armour2.png` used the milestone-(d) walking recipe instead,
because Muralla's armour shop is the first door a held Right reaches.

## Corrections found while pinning cavern 2's frontier (issue #31)

**`nav.c` `fixture_rows` did not wrap the ring's rows.**  The ring is 64 rows
and cyclic — `8024` (a platform's step down) and `80AF` (its step up) walk it
with `6D82`/`6D8E`, which wrap, and the port's own `fixture_shift_row` already
does `(f->row + dr) & 0x3F`.  Only the *survey's* idea of how far a shaft
reaches did not: it walked the map grid with `while (r > 0 …)` and
`while (r < MAP_ROWS - 1 …)` and stopped dead at rows 0 and 63.  MP20 is the map
that notices, because its top and bottom are one continuous band — the entry
from Satono puts Garland at row 62 with his feet on row 1 — and two of its five
elevators hang in it:

* **fix[0]**, column 102, record row 61.  Its three cells are free from row 55
  down through 63 and on into 0..5, with the row-6 rock for a floor: a
  fifteen-row shaft of which the old code saw nine.
* **fix[1]**, column 124, record row 61.  Free from row 57 to row 7 over the
  row-8 floor: fifteen rows, of which the old code saw seven.

`fixture_rows` is now `fixture_span`, which counts rows *up* and *down* from the
record row (still bounded by `FIX_ROW_SPAN`) and tests membership with
`(r - home) & 0x3F`, so a shaft that straddles the wrap is one interval instead
of two.  The port gains 42 nodes in MP20 and 19 of them are reachable from
Satono's right edge; `test_playthrough` asserts that `(102,63)`, `(102,1)` and
`(124,4)` are nodes and that the first two are walked.  It did **not** close
the frontier — that turned out to be in MP21, see "How MP21 crosses" — but it
is what made MP20 fix[1]'s shaft bottom visible as the third instance of the
one-way-drop pattern, and without it the diagnosis would have been two cases
instead of three.

## Doc corrections found while pinning cavern 2's frontier (issue #31)

Outside `port/`, **not** edited; each checked against `ndisasm` of the extracted
`fight.bin` (`ZELRES2/000_data.bin`, base `0x6000`) first.

**`docs/FIGHT.md` §5, "Horizontal", the conveyor bullet** — the last clause has
the direction backwards.  It reads

> Walking flag is cleared; walking *with* the belt is refused (`6655`/`67DA`).

`67DA` is inside `67C6` (walk **right**) and reads `cmp byte [0xff42],2 / jz
6837`; `6BC4` sets `[FF42]` to **2** for a tile in the `8018` list, and `6A9F`
turns `[FF42] == 2` into `jmp 66a5`, a push to the **left**.  So the belt that
refuses `walk_right` is the one pushing left — it is walking *against* the belt
that is refused, and `6655` is the mirror image in `663E` (walk left, `[FF42]
== 1`, the `801C` list, pushes right).  The sentence just before it is right:
holding the key against the belt does cancel the push (`6AA0 test al,8` /
`6AA8 test al,4`), so the two together mean a hero on a belt who holds "uphill"
stands still — a treadmill — rather than walking up it.  Suggested wording:
"walking *against* the belt is refused (`6655`/`67DA`), so holding the key
uphill only cancels the push."

**`docs/FIGHT.md` §3, `passable_wall`** — the row reads "value ≥ 0x40 … **or**
in the 8000 list", which is what `port/gfx.c` implements, but `6DE5` has a third
arm the table does not mention: when the scan of the 24-entry list misses,
`6E07` returns *not passable* for a value whose `& 0x9F` is `0x90` or `0x91`,
and passable for any other value with bit 7 set.  Since every value with bit 7
set is also ≥ 0x40 the only observable difference is sprite markers `0x90`,
`0x91`, `0xB0`, `0xB1`, `0xD0`, `0xD1`, `0xF0`, `0xF1` — object indices 0x10 and
0x11 — which the original treats as solid to the head and the port treats as
air.  No map in the game puts an object at those indices anywhere the hero's
head passes, so nothing observable changes; it belongs in the table as a
footnote rather than as a port bug.

**`docs/DOSBOX_RECIPE.md` wants a §9.5, "Walking inside a cavern"** — §9 and
§9.1 stop at the entry frame, and the run that produced
`docs/screenshots/cavern2_corridor.png` shows the restore route also works for a
scripted *walk*: Satono column 210, 0.6 s of Right off the right edge into MP20
(6,62), then seven seconds of held Right, which is deterministic (Garland falls
into the column-16 pit and stops against a fixed enemy at (37,12)).  The
timeline is in `port/README.md` under "Walking cavern 2 under DOSBox".  Worth
adding because it is the pattern any deeper ground truth will need, and because
it establishes that the game frame really is 84.5 ms under the harness's
`cycles=3000` (the walk lands within one column of the port's own 160-frame
run).

## Corrections found while opening cavern 2 (issue #31)

Two in `nav.c`, both about a patrolling platform, and both needed for MP21's
crossing (see "How MP21 crosses" for what they buy):

**A ledge beside a patrolling platform was probed with the platform going only
one way.**  `build_graph` set `ndir = 2` — probe the node once with the platform
travelling right and once travelling left — only for a node the platform *holds
up*.  For a node standing on rock beside one, `probe_fixture_for` brought the
platform alongside so the step onto it would exist at all, but always in the
one direction, and a step off a ledge is a drop of a row or two during which
the platform slides out from under the hero.  MP21's `fix[2]` is the case: the
step west off the column-13 ladder at (12,56) lands on it only while it is
moving **left**.  The second direction is offered now, and for every macro
rather than only the rides — but only when the platform's row is *below* the
node's feet.  A platform level with the ledge is a step across, which the
single-direction probe already covers, and probing it twice gates the ledge's
ordinary walks (plain rock, no platform involved) on two different platform
positions: doing it unconditionally cost MP30's column-58 ladder, where the
hero spent the whole frame budget jumping at the row-7 gallery with the
gallery's own nodes ready and the field's own next hop never executable.

**There was no two-frame walk macro.**  `MACRO` had `R`/`L` (one frame) and
`R4`/`L4` (four) and nothing between, which is exactly the granularity a step
onto a moving platform's *outermost* cell needs: one frame does not leave the
cell the hero started in, so `run_macro`'s settle loop returns him to the
source and `build_graph` drops the edge (`j == i`), and four carry him past the
end of the platform into thin air.  `R2`/`L2` are macros 17 and 18; `MACRO_MOVE_N`
is 19 and the rides moved to 19..21.  The edge they buy is MP21 (1,58) →
**(0,58)**, `fix[2]`'s leftmost cell at its west limit, from which the jump
across the ring's column wrap is a macro the graph already had.

Two route changes came with them, in `playthrough.c`:

* **MP30's column-58 ladder is named by its own nodes now.**  The waypoints were
  `(57,10)`, `(58,8)`, `(70,7)`; `(58,8)` is the *ladder tile*, not a cell the
  hero can occupy, and `P_CAV_CELL` finishes within one cell of its target, so
  "arriving" there could leave him a rung short with the gallery already out of
  reach.  They are `(57,11)`, `(57,5)`, `(63,7)`, `(70,7)` now — all nodes.
* **MP30's Key at (133,55) is collected**, because route 2 now spends a Key on
  MP20's (95,35) and the accounting is exact (seven Keys, seven locked doors).
  It is on MP30's row-54 shelf, which the crest ledge drops into one way only,
  so the route goes back through the *paired* (153,43) door from the MP31 side
  to fetch it, and climbs out by the column-131 ladder with waypoints on the
  row-42 shelf — that shelf is one of MP30's burning ones and the distance
  field's own next hop out of (131,44) is eight columns at once, which left the
  hero jumping at it and taking hazard damage until he died.

## Doc corrections found while opening cavern 2 (issue #31)

**In `port/README.md` itself (fixed here).**  The "Every town is a door into the
second half of the game" table gave Bosque's cave columns as 185 and 149.  Those
are the *cavern* coordinates in `bsmp`'s `[C00B]` records, `(185,19,0,MP30)` and
`(149,14,1,MP31)`; Bosque is 152 columns wide and has no column 185.  The town
columns are the ones in its `[C009]` door list — **142** for MP30 and **7** for
MP31 — which is what the capture table and route 2 have always used.

**Outside `port/`, not edited.**

`docs/ARCHITECTURE.md` (the `[C013]` row of the level-header table) and
`src/fight.c` (`MAP_START_COL`, and `snd_proximity`'s "distance-to-entrance")
both read the map header's start record as an *entrance*.  It is the opposite:
`[C013]/[C015]` is the cell a hero stands on to open the map's **locked
letter-B boss door**.

* MP10's is `(26,16)` and its boss door is `(26,15)`; MP20's is `(171,55)` and
  its boss door is `(171,54)`; MP31's is `(188,21)` and its boss door is
  `(188,20)`.  Every cavern that has a boss door has a start record one row
  below it, and the maps that do not (MP21, the boss rooms) have `0xFFFF`.
* Nothing enters a cavern there.  `7B32` (a door) and `6FF8` (a town gate) both
  carry their own destination; `99F4`, the death return, does read `[C013]` —
  but `99E5` has already set `[C4]` from `[C5]`, and `[C5]` is only ever written
  by `town.c`/`town.bin` (`p[0xC5] = town_map`) and by `99B4` (`0x80`, the
  castle), so the `[C013]` it reads is always a *town's* start column.
* The one live reader is `774E`, called every frame from `7202`'s neighbourhood:
  it takes `|hero_col - [C013]|` and `|hero_row - [C015]|` (mod 64), squares each
  through the `77C7` table `{0,1,4,9,…,225}`, and if the sum is in range indexes
  `77D7`, a run of `0x0F`s that tails off to `0x0E` and below — a value that
  *rises as the hero approaches*.  It is a proximity cue for the boss door, not
  a spawn point.

Suggested wording for `docs/ARCHITECTURE.md`: "C013 u16 goal col — the cell in
front of the map's locked boss door, read by 774E for the proximity cue in
[FF08]; 0xFFFF = none.  C015 u8 goal row."  And for `src/fight.c`:
`snd_proximity` is the *boss-door* proximity, not the entrance's.

`docs/FIGHT.md` §5's conveyor bullet needs one more clause beyond the direction
fix already reported: `695A` returns before it calls `6A67` whenever
`[FF3D] & 0x80` (the hero is rising), so `[FF42]` keeps the value the last
grounded frame left in it for the whole of a jump.  That is why a hero who jumps
*up* a left-pushing scree slope — MP20 (189,0), MP21 (37,26) — gets his two rows
of rise but no horizontal movement until the frame the rise ends, and so covers
one column instead of three.

## The sword was never drawn, and the coins were the wrong purse (issues #35, #36)

Two bugs a human found by playing, both invisible to 186 pixel comparisons
because every capture so far was an entry frame.

### #35 — Garland fought bare-handed

`port/combat.c` decoded `sword.grp`'s shapes for the *hit test* and nothing ever
drew them.  The engine draws the blade from the same resource, but through a
completely separate path:

* Kernel **mode 4** (`0x0B6F`) copies one section of `sword.grp` (ZELRES2[26])
  to `arena:B000` and relocates the first 15 words.  `sword_ptr_off[]`
  (`0x0BA0`) picks the section by `[0x92]`, and the mapping is now certain:
  **swords 1-3 use section 0, 4-5 section 1, 6 section 2** (`docs/FIGHT.md` §6
  marks this *uncertain* and guesses "levels 2 and 3" — it should be corrected).
* Every section has the same fixed layout after its `{u16 data_off, u16 ptr[14]}`
  header.  The 14 pointers are the cell-step lists `6F07` walks for the hit
  test; the art is at fixed offsets: `+01E` six slash frames facing right,
  `+07E` four upward-slash frames, `+0BE` one down-thrust, `+0CE`/`+12E`/`+16E`
  the same facing left, and `+17E`/`+18A`/`+192`/`+19E` their `{row, col}` cell
  offsets from the hero's top-left.  Each frame is **16 bytes = a 4×4 block of
  cell ids, column-major**, `0xFF` = empty (gfmcga `4013`/`4018`: the outer loop
  is `add di,8`, the inner `add di,0xA00`).
* A cell is 16 bytes: 8 rows of one big-endian 16-bit word = eight 2-bit pixels
  (`4039 lodsw / xchg al,ah`).  `4092` paints value 0 transparent, 1 and 2 in
  `[4FF5]` and 3 in `[4FF6]`, both from the six-word table at gfmcga `0x4086`
  = `{0109 0424 031B 0109 0424 3606}` indexed by `[0x92] - 1`.
* Draw order: gfmcga's row hook calls the hero at screen row `[84]-5` and the
  blade at `[84]+5` with the counter rising (`3E1D` returns while it is below
  `[84]-5`), so **the blade goes on top of the 3×3 fman frame**.
* `[FF46]` is incremented by the *renderer* (`3E45`) and the swing ends at
  `[FF46] >= 7` for a slash (6 drawn frames), `>= 5` for an upward slash (4),
  and never for a down-thrust because `6E61` rewrites `[FF46]` to 2 every frame.
  The port renders before `sword_apply` runs, so `attack_var` at draw time is
  exactly the `[FF46]` the original draws with — no fudge needed.

Half of the bug was in the *hero*, not the blade.  `7094`, immediately before
`GF_DRAW_HERO`, sets `[FF40] = attacking || casting`, `[FF41] = attack_type`
(1 for a cast) and `[FF3F] = [FF46]` / `[9F2B]`, and **both** overlay passes
branch on `[FF40]` (`3ACF`, `3C36`): the sword arm is the overlay at the
facing's own base +4 (slash) / +8 (up or cast) / +11 (thrust) plus
`[FF3F] >> 1`, and the shield arm is frame **79** (right) or **67** (left) plus
four per shield class plus the same variant.  The port had none of it, so
Garland kept his idle arms through every swing.

And a third thing fell out of it.  `draw_hero_frame` masked the frame byte with
`0x7F` and treated bit 7 as a mirror flag.  gfmcga `3CE8` is `mov ch,0x20 /
mul ch` — an 8-bit multiply of the **whole** byte, so it is a plain cell index
0..229 and there is no flip.  Every frame the old verify boxes covered uses
cells below 0x80, which is why it never showed; the frames that do use higher
cells are exactly the ones nobody had rendered — the attack and cast overlays
(35..42, 53..60, 67..90, cells `0x88`..`0xE5`), the crouching *shield* overlays
(43/44/46/47, 61/62/64/65, cells `0xBC`..`0xDF`) and the door-entry frame 30.
`fman.grp` also ends two bytes short of its last cell (`0x1FF0`, and cell
`0xE5` — used by the no-shield attack overlay facing right — needs `0x1FF2`),
so the loader now pads instead of dropping it; rounding down cost two pixels of
Garland's sleeve on every swing.

**Result:** `docs/screenshots/cavern_sword.png` (recipe B + one Space tap) is
reproduced by `--map 0 --pos 61 7 --script "X8" --screenshot 5` at
**32255/32256 pixels of the whole 320×200 screen**.  The one pixel that differs,
`(159,109)`, is the tail of that truncated `fman.grp` cell: the real game reads
three bytes of whatever was left in the arena past `0x7FF0`, so it is
uninitialised memory and cannot be reproduced from the resource.  Ten boxes
around it are 100%.

Two captures taken 4.5 s apart (`57.15` and `61.65` in the run below) are
byte-identical, which is what says the grab is not torn:

```
KEYS="<recipe B> 57:+space 57.08:-space 58.5:+space 58.58:-space \
      60:+space 60.08:-space 61.5:+space 61.58:-space" \
  tools/run_dosbox.sh /tmp/zdb 56 57.15 57.25 57.35 57.45 58.65 ... 61.95
convert shot_57.15.png -sample 320x240 ../docs/screenshots/cavern_sword.png
```

Only the capture 0.15 s after each tap has a blade on it; the swing is six
frames = 0.5 s and the harness spends ≈0.1 s per timeline event, so the later
shots in each burst land after it is over.

The twelve comparisons that go with it cover the whole screen bar `(159,109)`:

```make
	# --- the sword mid-swing (issue #35) -------------------------------
	./zeliard --dir ../zeliard --map 0 --pos 61 7 --headless --frames 8 \
		--script "X8" --screenshot 5 /tmp/zel_sword.png
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 160 94 32 24 --label "mid-swing: the blade (sword.grp section 0)"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 144 94 15 24 --label "mid-swing: Garland's sword-arm pose (fman 36/80)"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 48 94 96 24 --label "mid-swing: the playfield west of him"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 192 94 80 24 --label "mid-swing: the playfield east of the blade"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 48 14 224 80 --label "mid-swing: the band above Garland"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 48 118 224 40 --label "mid-swing: the band below Garland"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 159 94 1 15 --label "mid-swing: his last sprite column, above (159,109)"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 159 110 1 8 --label "mid-swing: his last sprite column, below (159,109)"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 0 158 320 42 --label "mid-swing: the HUD strip"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 0 0 48 158 --label "mid-swing: the left stone frame"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 272 0 48 158 --label "mid-swing: the right stone frame"
	python3 tools/compare_shot.py /tmp/zel_sword.png ../docs/screenshots/cavern_sword.png \
		--box 48 0 224 14 --label "mid-swing: the strip above the playfield"
```

**Known deviation:** the port still runs a six-frame *upward* slash where `3E81`
gives four.  Cutting it derails `make playthrough`'s route 2 (it runs out of
frames in MP20), so `combat.c` keeps 6 for the hit test and `gfx.c`'s
`SWORD_FRAMES` carries the real counts for the drawing.  Only the last two hit
frames of an upward slash are extra.

### #36 — the coins were paying gold

The engine has two purse adders and they are not the same purse:

```
916B  add [0x86],ax / adc byte [0x85],0 / call [cs:0x2016]   -> GOLD  [85..87]
917C  add [0x8b],ax / jnc / mov word [0x8b],0xffff
                    / call [cs:0x2014]                       -> ALMAS [8B]
```

`[cs:2016]` is `vid_num_gold`, `[cs:2014]` is `vid_num_almas`.  Only the
**treasure box** pays gold in a cavern (`8F4A`/`8F56`/`8F68`/`8F74` all
`jmp 0x916b`, 50/100/500/1000).  Every **coin** — item states 0x14, 0x15 and
0x1B, `8FCC`/`8FD9`/`8FE2` — and the **boss award** (`71F2`, `[[A002]+9]`)
`call 0x917c` and pay 1 / 10 / 100 **almas**.  That is the whole economy: almas
are what a cavern drops and what the town bank exchanges for gold at the town's
own rate (`docs/TOWN.md` "Balance"), which is why `[8B]` is only halved on death
while the gold is wiped.

The port paid all of it into `[85..87]`, so the ALMAS counter never moved and
the bank had nothing to exchange.  `combat.c` now has `almas_add` (917C,
saturating at 0xFFFF like `9182`) next to `gold_add` (916B), and `enemy.c`'s
coin arm calls it.  The HUD was never wrong: `render_hud` already reads
`g->almas` for the `[2014]` digits at (152,187).

`docs/FIGHT.md` §8 says "`8FC0` pays 100 **gold**" and `src/fight.c`'s
`gold_add` comment says `917C` — both should say almas.

### The intro must be silent (#37)

`GAME.BIN A080` reads `[FF77]` and, with no command-line argument, jumps into opdemo
*before* it has read any level record; the first score the game plays is `zopn.msd` at the
title (opdemo `622E`).  The port has to build its scaffold `Game` first, and
`shell_load_enemy_banks` ends with the level record's `audio_music()` (fight.bin `7E93`),
so MP10's **mus1** used to start at frame 0 and play over the whole prologue.
`audio_music_hold()` gates the 9E53-table path only — `audio_music_play_res()`, which is how
opdemo/enddemo/rokademo call INT 60h AX=0, is never held — and `main.c` holds it from before
`shell_init` until the demo hands back at `6A41`.  `--music N` clears the hold.

### The edge exit keeps the backdrop (#38)

`check_edge_exit` (`6CB5`/`6CF5`) reaches `change_town_map` (`6D30`) and re-enters town.bin at
**`60B7`**, not `601E`.  Everything above `60B7` — `load_backdrop_module` (`6AAF`),
`load_tileset_and_paint_backdrop` (`6AA2`), `GT_CAPTURE_BACKDROP` — is skipped, so the ympd
panorama, the captured y78..101 strip and the parallax strips stay on screen exactly as the
previous map left them.  The port's `TOWN_TO_TOWN` hand-off calls `town_init()`, which
`memset`s the `Town`, and it restored `user`/`present`/`font`/`dir`/`pics` but **not `back`**:
walking from the castle into Muralla left `t->back` NULL, so `town_render` painted rows 14..77
flat `SKY_IDX` and the mountains vanished.  One line missing since Sprint 17.

### The town parallax phase, and where the hero starts

The strips slide the same way the map does, so the phase is `-back_steps * {4, 8, 16}` mod 112,
not `+`.  Eleven DOSBox frames of one held-Right walk fit `(entry_scroll_col - scroll_col) mod 14`
exactly in both towns.  `town.png` alone is blind to the sign (179 and -(48+179) are both 11 mod
14), which is why the EGA strip box passed either way.  Separately, `GAME.BIN A1CB` enters town.bin
with the page holding `[80]`/`[83]` — STDPLY.BIN's scroll 30 / column 10 — while the map's `C013`
is the *death* return; the port was booting the castle at scroll 17 / column 34.
`playthrough.c` still uses `C013` for its castle entry: same bug, tracked separately.

## Android build

`packaging/android/` is a Gradle project around SDL2's own `SDLActivity`
(SDL 2.30.9, the same pin as the Windows build, checksum-verified by
`fetch-sdl.sh`).  `port/*.c` (the `zeliard` object list, `net_stub.c`, no tests)
is compiled by CMake as `libmain.so` next to `libSDL2.so`; SDL owns the window,
touch, audio and controllers, and `main()` becomes `SDL_main` through
`SDL_main.h`.  applicationId `com.awkto.zeliard.port`, minSdk 21, ABIs
arm64-v8a, armeabi-v7a, x86_64.

It is built only in CI (`.github/workflows/android.yml`: pushes to `ci/android*`,
manual dispatch, `v*` tags): the debug-signed APK is a workflow artifact, and on
a tag it is attached to the release.  The Android SDK/NDK are not needed locally.
TODO: a stable release-signing key (the emulated APKs' secrets are not reused).

* **Game files** are never bundled.  Copy `ZELRES1-3.SAR`, `GAME.BIN`, ... into
  `Android/data/com.awkto.zeliard.port/files/game/` (the app's external storage,
  `SDL_AndroidGetExternalStoragePath()/game`; no permission needed; a file
  manager or `adb push` reaches it).  Without them the app says so and where.
  A folder/zip picker (Storage Access Framework) is a later step.
* **Lifecycle** (`#ifdef __ANDROID__` in `main.c`'s event pump, engine untouched):
  going to the background pauses the game and quick-saves (#52); coming back
  resumes it.  The Back button opens the in-game menu (#139, the mobile layout) instead of closing the app.
* The touch overlay (#54) is in its `auto` mode: it shows on the first touch.
* Not verified on a device or emulator yet.
