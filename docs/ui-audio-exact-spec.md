# Super Hexagon — Exact UI, Audio, Death & Morph Specification

Verified directly from the unstripped Linux x86-64 Steam binary (`~/.local/share/Steam/steamapps/common/Super Hexagon/SuperHexagon`). All addresses, offsets, RGB values, coordinates (baseline `768×480`), and 60 fps frame counts come straight from disassembly.

> **Important Corrections vs. Prior `docs/polish-spec.md`:**
> 1. **Stage Select LOCKED palette is `PAL 100` (neutral gray), NOT `PAL 101` (dark red).** `PAL 101` is ONLY used for `menu_substate == 2` ("CLEAR RECORDS?" confirmation screen).
> 2. **Player death visual is a flat 2D (`z = 0.0`) expanding hollow triangular shockwave ring, NOT a 3D extruded prism.**
> 3. **The literal string `"GAME OVER"` is NEVER rendered on screen** (only spoken via `gameover.ogg`).

---

## Struct Offset Quick Reference

`superhex` embeds:
- `gameclass` at `superhex + 0x18`
- `graphicsclass` at `superhex + 0xbfc8`
- `musicclass` at `superhex + 0x1e4a8`
- `helpclass` at `superhex + 0x3bf30`

Key `gameclass` fields (add `+0x18` for `superhex` offset):
| `gameclass` | `superhex` | Type | Meaning |
|---|---|---|---|
| `+0xd0` | `+0xe8` | `float` | `flashlight_timer` (pure white full-screen flash) |
| `+0xec` | `+0x104` | `float` | `death_timer` (`0.0` alive, `1.0..100.0` dead) |
| `+0xf4` | `+0x10c` | `int` | `center_r` (`40` gameplay, `320` death/title/menu) |
| `+0xfc` | `+0x114` | `int` | `sides` (`6`, `5`, `4`) |
| `+0x104` | `+0x11c` | `float` | `board_rot` (degrees) |
| `+0x150` | `+0x168` | `double` | `side_shrink` (`0.0..1.0` during morph) |
| `+0x158` | `+0x170` | `int` | `morph_state` (`0`..`5`) |
| `+0x15c` | `+0x174` | `int` | `side_angle = int(360.0 / (sides - side_shrink))` |
| `+0x287c` | `+0x2894` | `float` | `score` (60 fps frames) |
| `+0x28c8` | `+0x28e0` | `float` | `death_wall_speed` (`0.0` crash freeze, `-40.0` fly-out) |
| `+0x28d4` | `+0x28ec` | `int` | `player_angle` (degrees) |
| `+0x28e4` | `+0x28fc` | `float` | `player_lean` (`-10..+10`) |
| `+0x28f0` | `+0x2908` | `int[6]` | `best_time[0..5]` (frames) |
| `+0x2914` | `+0x292c` | `float` | `new_record_banner_timer` (set to `45.0f`) |
| `+0x2918` | `+0x2930` | `float` | `hud_slide_anim` (set to `30.0f`, `-3.0*delta/f`) |
| `+0x291c` | `+0x2934` | `float` | `levelup_banner_timer` |
| `+0x2920` | `+0x2938` | `int` | `current_rank` (`0..5`) |
| `+0x2924` | `+0x293c` | `int` | `rank_milestone_reached` (`0..6`) |
| `+0x53dc` | `+0x53f4` | `float` | `rot_y` (3D tilt angle, driven by `seekangle`) |
| `+0x53fc` | `+0x5414` | `int` | `hyper_bg_swap` |
| `+0x540c` | `+0x5424` | `int` | `gamemode` (`-1` Title/Menus, `-2` Stage Select, `0/1/2` Playing, `4` Secret Ending) |
| `+0x5418..+0x5420` | `+0x5430..+0x5438` | `int[3]` | `won_normal[0..2]` (unlocks Hyper 0/1/2) |
| `+0x5448` | `+0x5460` | `int` | `menu_substate` (`0` Title, `1` Credits, `2` Clear Records, `3` High Scores, `4` Options, `5` Leaderboards/Achievements, `9` Arcade Name, `10` Overscan) |
| `+0x544c` | `+0x5464` | `int` | `stage_cursor` (`0`=HEX, `5`=HEXER, `4`=HEXEST, `3`=HYP HEX, `2`=HYP HEXER, `1`=HYP HEXEST) |
| `+0x5458` | `+0x5470` | `float` | `ui_slide` |
| `+0x5460` | `+0x5478` | `bool` | `hyper` |
| `+0x5490/+0x5494` | `+0x54a8/+0x54ac` | `int` | Rank 5 = `0xe10` (`3600` = 60s), Rank 6 = `0x1c20` (`7200` = 120s) (`0x447ca7..0x447cb1`) |
| `+0x556c` | `+0x5584` | `int` | `win_flag` (`0` normal, `1` level complete, `2` game complete, `3` secret ending) |

---

## 1. Complete Audio Specification (`musicclass`)

### 1.1 Asset IDs (`musicclass::loadmusic()` @ `0x475780..0x476020`)

**Music tracks (`musicclass::play(int)` @ `0x4771d0`):**
- `1`: `music/music1.dat` (`0x4757e3`, `.rodata 0x59610c`) — Courtesy (Hexagon / Hyper Hexagon)
- `2`: `music/music2.dat` (`0x47584a`, `.rodata 0x59611d`) — Otis (Hexagoner / Hyper Hexagoner)
- `3`: `music/music3.dat` (`0x4758b1`, `.rodata 0x59612e`) — Focus (Hexagonest / Hyper Hexagonest)
- `4`: `music/music4.dat` (`0x475918`, `.rodata 0x59613f`) — Hyper Hexagonest final/climax track
- `5`: `music/music5.dat` (`0x47597f`, `.rodata 0x596150`) — Secret Ending track

**SFX (`musicclass::playef(int)` @ `0x476be0`, `sfx[0..15]` at `musicclass + 0x1d660 + id*0x40`):**
| ID | File | Load Addr | `.rodata` |
|---:|---|---|---|
| `0` | `sounds/begin.ogg` | `0x475a11` | `0x596161` |
| `1` | `sounds/excellent.ogg` | `0x475a75` | `0x596172` |
| `2` | `sounds/gameover.ogg` | `0x475ad9` | `0x596187` |
| `3` | `sounds/start.ogg` | `0x475b3d` | `0x59619b` |
| `4` | `sounds/die.ogg` | `0x475ba1` | `0x5961ac` |
| `5` | `sounds/rankup.ogg` | `0x475c05` | `0x5961bb` |
| `6` | `sounds/line.ogg` | `0x475c69` | `0x5961cd` |
| `7` | `sounds/triangle.ogg` | `0x475ccd` | `0x5961dd` |
| `8` | `sounds/square.ogg` | `0x475d31` | `0x5961f1` |
| `9` | `sounds/pentagon.ogg` | `0x475d95` | `0x596203` |
| `10` | `sounds/hexagon.ogg` | `0x475df9` | `0x596217` |
| `11` | `sounds/menuselect.ogg` | `0x475e5d` | `0x59622a` |
| `12` | `sounds/menuchoose.ogg` | `0x475ec1` | `0x596240` |
| `13` | `sounds/awesome.ogg` | `0x475f25` | `0x596256` |
| `14` | `sounds/wonderful.ogg` | `0x475f89` | `0x596269` |
| `15` | `sounds/superhexagon.ogg` | `0x475fed` | `0x59627e` |

### 1.2 Playback & Mixing Mechanics
- **`playef(id)` (`0x476be0`)**: Calls `ofSoundPlayer::play()` immediately with **NO queue**. Consecutive `playef()` calls play **SIMULTANEOUSLY** (layered).
- **`play(id)` (`0x4771d0`)**: Starts track and sets `fadein_timer = 30.0f` (`+0x1da6c`); `processmusicfadein()` (`0x4770e0`) ramps volume linearly `(30.0 - t)/30.0` over **30 frames (0.50s)**.
- **`fadeout()` (`0x477570`)**: If `fadeout_timer == 0.0f` (`+0x1da68`), sets `fadeout_timer = 46.0f`; `processmusicfade()` (`0x476ff0`) decrements by `delta` and sets volume `t / 45.0f` (linear fade over **46 frames ≈ 0.767s**), then calls `stop()` and sets `current_track = -1`.
- **`stop()` (`0x477540`)**: Immediately halts current track.

### 1.3 Direct Answers to Key Audio Questions
1. **Does `start.ogg` (3) + `begin.ogg` (0) play together?** **YES — ALWAYS simultaneously on every stage start and retry** (`0x46e5a9/b6`, `0x46ec22/2f`, `0x46d636/43`), immediately after `music.play(1/2/3)`.
2. **Does `rankup.ogg` (5) + `line..hexagon.ogg` (6..10) play together?** **YES — ALWAYS simultaneously** (consecutive `playef(5)` then `playef(6..10)` in the same frame; `0x4719a8/b5`, `0x473ca6/b3`, `0x473cfe/0b`, `0x473d56/63`, `0x473dae/bb`, and `0x473b40/4d` for Rank 6 + `awesome.ogg`).
3. **Does music play in any menu?** **NO.** `setup()` (`0x47a83c`) calls `musicclass::stop()`. Menus (Title, Stage Select, Options, Credits, High Scores, Clear Records) are completely silent of music. Music ONLY plays during active gameplay (`play(1..4)`) and the Secret Ending (`play(5)`).
4. **What plays when pressing Confirm on a LOCKED stage?** **NOTHING — completely silent.** At `0x46e680` (Hyper Hexagon), `0x46e745` (Hyper Hexagoner), and `0x46d992` (Hyper Hexagonest), if `won_normal[i] != 1`, it jumps straight to `0x46d99f` (`[superhex+0x140] = 1`) with **zero `playef()` calls**.

### 1.4 Complete Event → Audio Mapping (Every Callsite)

| Event | Exact Calls | Callsite(s) |
|---|---|---|
| **Boot / Title screen** | `music.stop()` at boot; timer `45.0f` (0.75s) counts down, then **`playef(15)`** (`superhexagon.ogg`) | `setup` `0x47a83c`, `0x47a88c`; `gamelogic` `0x471e73` |
| **Title menu nav (L/R/U/D)** | **`playef(12)`** (`menuchoose.ogg`) | `gameinput` `0x46e86d`, `0x46f0c6`, `0x46f10a`, `0x46f3d9`, `0x46f432`, `0x46f58e` |
| **Title menu confirm** (Start Game → Stage Select, Options, Credits, Clear Records) | **`playef(11)`** (`menuselect.ogg`) | `gameinput` `0x46e902`, `0x46e94b`, `0x46f330`, `0x46f9f7`, `0x46fa39`, `0x46e54c`, `0x46e700` |
| **Stage Select nav (Left/Right)** | **`playef(12)`** (`menuchoose.ogg`) | `gameinput` `0x46e26d`, `0x46eb2b`, `0x46eb74`, `0x46f668`, `0x46f970` |
| **Stage Select confirm UNLOCKED** | **`music.play(1/2/3)`** + **`playef(0)`** (`begin.ogg`) + **`playef(3)`** (`start.ogg`) simultaneously | Stage 0: `0x46e59f/a9/b6`; Stage 1: `0x46ec18/22/2f`; Stage 2: `0x46d62c/36/43` |
| **Stage Select confirm LOCKED** | **None (silent)** | `gameinput` `0x46e680`, `0x46e745`, `0x46d992` → `0x46d99f` |
| **Stage Select Back / Cancel / ESC to menu or stage select** | **`playef(5)`** (`rankup.ogg` used as back/transition chime!) | `gameinput` `0x46da6c`, `0x46da82`, `0x46dcd2`, `0x46dd99`, `0x46de6e`, `0x46dfa3`, `0x46e077`, `0x46e0bf`, `0x46e3e4`, `0x46ea00`, `0x46ed66`, `0x46f05c`, `0x46f4d4` |
| **Game Over Retry** | Same exact path as Stage Start: **`music.play(1/2/3)`** + **`playef(0)`** (`begin.ogg`) + **`playef(3)`** (`start.ogg`) | `gameinput` `0x46d510..0x46d643`, `0x46e59f..b6`, `0x46ec18..2f` |
| **Rank-Up 1 (10s = 600f)** | **`playef(5)`** (`rankup.ogg`) + **`playef(6)`** (`line.ogg`) simultaneously | `gamelogic` `0x4719a8`, `0x4719b5` |
| **Rank-Up 2 (20s = 1200f)** | **`playef(5)`** + **`playef(7)`** (`triangle.ogg`) simultaneously | `gamelogic` `0x473ca6`, `0x473cb3` |
| **Rank-Up 3 (30s = 1800f)** | **`playef(5)`** + **`playef(8)`** (`square.ogg`) simultaneously | `gamelogic` `0x473cfe`, `0x473d0b` |
| **Rank-Up 4 (45s = 2700f)** | **`playef(5)`** + **`playef(9)`** (`pentagon.ogg`) simultaneously | `gamelogic` `0x473d56`, `0x473d63` |
| **Rank-Up 5 / 60s Win (`3600f`)** | **`playef(5)`** + **`playef(10)`** (`hexagon.ogg`) simultaneously + `winlevel()` | `gamelogic` `0x473dae`, `0x473dbb` |
| **Rank-Up 6 / 120s (`7200f`)** | **`playef(5)`** + **`playef(13)`** (`awesome.ogg`) simultaneously | `gamelogic` `0x473b40`, `0x473b4d` |
| **Mid-run stage warp (`changetostage` 60s→Hyper)** | **`music.play(2 or 3)`** + **`playef(13)`** (`awesome.ogg`) + **`playef(3)`** (`start.ogg`) simultaneously | `changetostage` `0x440e71/7e/8b`, `0x440fe1/ee/fb` |
| **Hyper Hexagonest climax music** | **`music.play(4)`** | `gamelogic` `0x4722f2`, `0x472d0b` |
| **Mid-run New High Score** | **`playef(1)`** (`excellent.ogg`) + **`playef(3)`** (`start.ogg`) simultaneously | `gamelogic` `0x471935`, `0x471942` |
| **Death (frame 0 of crash)** | **`music.fadeout()`** (46f linear) + **`playef(4)`** (`die.ogg`) | `gamelogic` `0x4715c7`, `0x4720aa` |
| **Game Over voice (frame 10 of death)** | **`playef(2)`** (`gameover.ogg`) — skipped if tutorial, `win_flag > 0`, or arcade name entry | `gamelogic` `0x4728ca` (guarded at `0x470ed5..0x470f1c`) |
| **Win / Stage Complete celebration (`center_r >= 200` after death)** | **`playef(14)`** (`wonderful.ogg`) once per run | `gamelogic` `0x471cbe` |
| **Death finishes (`center_r > 320`, frame 74)** | **`music.stop()`** | `gamelogic` `0x471d0f` |
| **Secret Ending** | **`music.play(5)`** + **`playef(3)`** (`start.ogg`); `music.stop()` at `t > 163,499ms` | `secretending` `0x440c72/7f`; `gamelogic` `0x472204` |
| **Credits / Options / Key Rebind** | Nav: **`playef(12)`** (`menuchoose`); Toggle/Confirm/Keybind: **`playef(11)`** (`menuselect`); Back: **`playef(5)`** (`rankup`) | `generickeypoll` `0x46bb6d..0x46c557`; `gameinput` `0x46eddc..0x46ffab` |
| **Clear Records Confirm** | **`playef(4)`** (`die.ogg`) + `clearscore()` | `gameinput` `0x46f274` |

---

## 2. Title Screen & Stage Select Layout + Colors

### 2.1 Exact Palettes (`graphicsclass::setpal(int, bool)` @ `0x464ef0`)

Slot meanings across rendering:
- `slot 0`: Dark background wedge (`bg1`)
- `slot 1`: Light background wedge (`bg2`)
- `slot 2`: Walls / primary foreground
- `slot 3`: Center polygon outline / secondary foreground
- `slot 4`: Center polygon fill (and player triangle on Stage Select cursors 1/4)
- `slot 5`: Player triangle (and alternate center/UI shade)
- `slot 6`: Highlight / accent
- `slot 7`: Border / shadow / `LOCKED` text / shockwave ring
- `slot 8`: 5-sided 3rd background wedge (when `sides == 5`)

**`autopal(bool)` (`0x464580`)** computes derived slots from `slot 0` and `slot 2` (for palettes `0` and `3`):
- `slot 1 = min(255, int(slot 0 * 1.5))`
- `slot 3 = int(slot 2 * 0.88)`
- `slot 4 = int(slot 2 * 0.64)`
- `slot 5 = int(slot 2 * 0.37)`
- `slot 6 = min(255, int(slot 2 * 1.84))` (if not overwritten)
- `slot 7 = min(255, int(slot 2 * 1.40))` (if not overwritten)
- `slot 8 = (slot 0 + slot 1) / 2` (`sar 1` at `0x464a55`)

**Exact RGB Table for Title, Stage Select & Clear Records:**

| Screen / Stage | Pal ID | `setpal` Addr | `drawborder` | Slot 0 (bg1) | Slot 1 (bg2) | Slot 2 (fg/walls) | Slot 4 (center) | Slot 5 (player/alt) | Slot 7 (border/text) |
|---|---:|---|---:|---|---|---|---|---|---|
| **Title / Menus** | `100` | `0x465708` | `0` | `(38,38,38)` | `(48,48,48)` | `(121,121,121)` | `(82,82,82)` | `(64,64,64)` | `(121,121,121)` |
| **Stage Select LOCKED** (cursors 1/2/3 when `won==0`) | **`100`** | `0x465708` | `0` | `(38,38,38)` | `(48,48,48)` | `(121,121,121)` | `(82,82,82)` | `(64,64,64)` | `(121,121,121)` |
| **Clear Records Confirm** (`sub==2` ONLY!) | **`101`** | `0x465d40` | `0` | `(38,7,7)` | `(48,9,9)` | `(121,24,24)` | `(82,16,16)` | `(64,6,6)` | `(121,24,24)` |
| **HEXAGON** (cursor `0`) | `0` | `0x465c30` | `0` | `(71,17,5)` | `(106,25,7)`* | `(193,17,30)` | `(123,10,19)`* | `(71,6,11)`* | `(224,27,48)` |
| **HEXAGONER** (cursor `5`) | `5` | `0x4665f8` | **`1`** | `(0,0,0)` | `(40,20,0)` | `(255,128,0)` | `(255,128,0)` | `(64,32,0)` | `(255,128,0)` |
| **HEXAGONEST** (cursor `4`) | `10` | `0x466030` | `0` | `(11,82,0)` | `(17,99,0)` | `(70,249,16)` | `(31,166,0)` | `(70,249,16)` | `(70,249,16)` |
| **HYPER HEXAGON** (cursor `3`, unlocked) | `3` | `0x4650d8` | `0` | `(0,69,68)` | `(0,103,102)`* | `(15,186,186)` | `(9,119,119)`* | `(5,68,68)`* | `(15,183,185)` |
| **HYPER HEXAGONER** (cursor `2`, unlocked) | `6` | `0x465408` | **`1`** | `(0,0,0)` | `(40,20,0)` | `(255,128,0)` | `(255,128,0)` | `(64,32,0)` | `(255,128,0)` |
| **HYPER HEXAGONEST** (cursor `1`, unlocked) | `9` | `0x465229` | `0` | `(76,76,76)` | `(96,96,96)` | `(242,242,242)` | `(164,164,164)` | `(242,242,242)` | `(242,242,242)` |

\* Computed by `autopal(bool)`. Note: In `PAL 5` / `PAL 6` (Hexagoner / Hyper Hexagoner), `drawborder = 1` (`0x44d242`, `0x44d071`, `0x44cd18`) draws a 2px `slot 7` `(255,128,0)` orange border around black skew GUI boxes so black panels don't blend into the `(0,0,0)` background!

**When `PAL 101` (dark red) IS used — ONLY 3 callsites in the entire binary:**
- `gameinput` @ `0x46e569`, `0x46e71d`, `0x46fa14`: all set `menu_substate = 2` (Clear Records confirmation) and call `setpal(101, 0)`.
- Screen text (`drawgui_text` @ `0x4547b4..0x454956`): `"WARNING"` (scale 3), `"THIS WILL DELETE YOUR PROGRESS"`, `"ARE YOU SURE?"`, top-right `"ESC - CANCEL"`, bottom `"PRESS SPACE TO CONFIRM"`.

**Stage Select palette callsites (`gamelogic`):**
- Cursor `0`: `setpal(0)` (`0x471d49`)
- Cursor `5`: `setpal(5)` (`0x472419`)
- Cursor `4`: `setpal(10)` (`0x4723f4`)
- Cursor `3`: `won_normal[0] == 1 ? setpal(3) (0x4726a0) : setpal(100) (0x471e98)`
- Cursor `2`: `won_normal[1] == 1 ? setpal(6) (0x472669) : setpal(100) (0x471e98)`
- Cursor `1`: `won_normal[2] == 1 ? setpal(9) (0x471a64) : setpal(100) (0x471e98)`

### 2.2 Title Screen Layout (`gamemode == -1, menu_substate == 0`)

- **Palette**: `PAL 100` (neutral gray), set by `prepareGame()` (`0x47a691`) and whenever returning to Title (`0x46daca`, `0x46ddb9`, `0x46de8e`, `0x46e09e`, `0x46e0df`, `0x46f2bf`, `0x46fa5d`).
- **3D Background (`transformscene` @ `0x4210d8`)**: Rotating 6-sided board with `center_r = 320`, `z += 1500.0`, tilted `rotatepointy(i, -55)`.
- **Logo (`drawgui_text` @ `0x45047b..0x450526`) — COMPLETELY STATIC (ZERO BOBBING):**
  - `"SUPER "` — `bigprint(x=0, y=124 [gfx+0x108], RGB=(255,255,255), centered=true, scale=5)`
  - `"   HEXAGON"` — `bigprint(x=-10 [-toX(10)], y=210 [gfx+0x10c], RGB=(255,255,255), centered=true, scale=3)`
  - Neither `y` receives any sine/glow/pulse offset.
- **Corner Tabs (`drawgui_shapes` @ `0x44c18b..0x44c1f4`, `0x44c8e1..0x44c949`; `drawgui_text` @ `0x45064b`, `0x451143`):**
  - **Top-right tab**: Black (`-1`) skewed tab (`y=0..30`, `[gfx+0x6c]=30`) with `"ESC - QUIT"` (`+0x54e0`) in white `(255,255,255)` (`rprint`).
  - **Top-left tab**: Only shown when `bfa4 == 1` (`"ACHIEVEMENTS"` @ `0x44c8ea`, `0x451143`). On desktop/gamepad (`bfa4 == 0`), there is no top-left tab.
- **Center Menu Button (`bfa4 == 0`, `drawgui_shapes` @ `0x44cf00..0x44cfb2`; `drawgui_text` @ `0x450563..0x450620`, `0x4540e8`, `0x456700`, `0x456dcd`):**
  - Centered black skew button at `y = 320` (`[gfx+0x110]`), flanked by left/right arrow buttons (`drawleftbutton`/`drawrightbutton` at `y = 480 - 150 = 330`, width `80`).
  - Cycles 3 options via `cursor = [game+0xbfa8]`: `0 = "START GAME"`, `1 = "OPTIONS"`, `2 = "CREDITS"`.
  - Text color pulses gently: `RGB = (225 - help.glow, 225 - help.glow, 225 - help.glow)` (`0x4540e8`, `f32=225.0`, `help.glow` oscillates `2..62`, so RGB oscillates `163..223`).
  - Below/hint prompt: `"+0x5528"` (`"PRESS SPACE TO SELECT"` / `"PRESS A TO SELECT"`) in white `(255,255,255)`.

### 2.3 Stage Select Layout (`gamemode == -2`)

All baseline coordinates for `768×480` from `graphicsclass::initgfx()` (`0x4679e7..0x467b86`):
- `gfx+0x6c = 30` (top corner tab height)
- `gfx+0x70 = 80` (left/right arrow button width)
- `gfx+0x74 = 75`, `gfx+0x78 = 200` (header band `y = 75..200`, height `125px`)
- `gfx+0x7c = 150` (arrow button `y = 480 - 150 = 330`)
- `gfx+0x80 = 50`, `gfx+0x84 = 25` (line offsets inside header band)
- `gfx+0x114 = 130` (bottom hexagon center shift: `cy = 240 + 130 = 370`)

**Corner Tabs (`drawgui_shapes` @ `0x44b8b8..0x44ba27`; `drawgui_text` @ `0x44f466`):**
- **Top-left tab (`y = 0..30`, black `-1`, `drawskewpoly_center_button`)**: `"+0x5500"` — `"TAB - HIGH SCORES"` (keyboard) / `"Y - HIGH SCORES"` (gamepad), white `(255,255,255)`.
- **Top-right tab (`y = 0..30`, black `-1`, `drawskewpoly_center_button`)**: `"+0x54a8"` — `"ESC - RETURN TO MENU"` (keyboard) / `"B - RETURN TO MENU"` (gamepad), white `(255,255,255)`.
- **Left & Right navigation arrow buttons**: `drawleftbutton` (`x=0, y=330, w=80`) and `drawrightbutton` (`x=688, y=330, w=80`).

**Header Band (`y = 75..200`, black `-1` via `drawskewpoly_center`, `0x44baab` / `0x44cfe3`):**
- **UNLOCKED stages** (`0x450940`, `0x454180`, `0x45446e`, `0x452c7d`, `0x453120`, `0x456385`):
  - **Stage Name** (`bigprint`, `scale=2`, centered, `y = 75`):
    - Cursor `0`: `"HEXAGON"` / `"HARD"`
    - Cursor `5`: `"HEXAGONER"` / `"HARDER"`
    - Cursor `4`: `"HEXAGONEST"` / `"HARDEST"`
    - Cursor `3`: `"HEXAGON"` + `"HYPER MODE"` tag (top-right of header band, `rprint`) / `"HARDESTER"`
    - Cursor `2`: `"HEXAGONER"` + `"HYPER MODE"` tag / `"HARDESTEST"`
    - Cursor `1`: `"HEXAGONEST"` + `"HYPER MODE"` tag / `"HARDESTESTEST"`
  - **Line 2 (`y = 75 + 50 = 125`)**: `"DIFFICULTY:"` in muted gray `(164,164,164)` (`0xa4`) + difficulty word (`"HARD"`..`"HARDESTESTEST"`) in white `(255,255,255)`.
  - **Line 3 (`y = 75 + 50 + 25 = 150`)**: `"BEST TIME:"` (`0x453007`, or `"TOP SCORE:"` in arcade mode) + formatted `MM:SS` in white `(255,255,255)`.
- **LOCKED stages** (cursors `3, 2, 1` when `won_normal[0/1/2] == 0`):
  - Palette is **`PAL 100`** (neutral gray).
  - **`"LOCKED"`** (`0x44f3c8..0x44f427`): `bigprint(scale=2, centered=true)` at `y = 75 + 10 = 85` in **palette `slot 7` = `(121,121,121)` gray**.
  - **Unlock hint** (`0x4550c2`, `0x455057`, `0x45403e`): `print(centered=true)` at `y = 75 + 50 + 25 = 150` in **pure white `(255,255,255)`**:
    - Cursor `3`: `"COMPLETE HEXAGON TO UNLOCK"`
    - Cursor `2`: `"COMPLETE HEXAGONER TO UNLOCK"`
    - Cursor `1`: `"COMPLETE HEXAGONEST TO UNLOCK"`

**Bottom Hexagon & Orbiting Player Triangle (`gamelogic` @ `0x472349..0x4723ac`, `transformscene` @ `0x421096`, `compose3dframe`, `draw3dscene`):**
- Coordinate convention (`helpclass::init` @ `0x46ad30`): `x = r * sin(ang)`, `y = r * cos(ang)` (`0° = DOWN`, `90° = RIGHT`, `180° = UP`, `270° = LEFT`).
- `board_rot = (540 - player_angle) % 360`, so `(player_angle + board_rot) % 360 == 180°` — the player triangle is pinned at **12 o'clock (straight UP)** while the hexagon rotates underneath as you switch stages (`60°` step per cursor, smoothly turning at `6°/frame` over `10` frames in `gameinput` @ `0x46d8c0..0x46d8f2`).
- With resting `player_angle = 30° + 60°*k`, `board_rot = 150° - 60°*k` → **flat horizontal edges at top (`150°..210°`) and bottom (`330°..30°`)**!
- 3D camera: `seekangle(45)` called twice/frame (`rot_y → 45°`), `transformscene` applies `rotatepointx(i, -player_lean)` and shifts screen center down by `cy += 130` (`y = 370`).
- **Player triangle + shadow**: Drawn in `slot 4` (cursors `1` & `4`) or `slot 5` (all other cursors) at `z = 0.0`, PLUS a **drop-shadow triangle at `z = -6.0` in `slot 7`**!

---

## 3. In-Game HUD, Exact Death Sequence & Game Over Layout

### 3.1 GUI Opacity & Borders (`drawgui3dquad` @ `0x41fdb0`, `drawguipoly` @ `0x4430d0`, `drawskewpoly_*`)
- **ALL GUI panels are 100% OPAQUE (`alpha = 0xff`)**. `drawguipoly` hardcodes `col = -1` = pure opaque black `(0, 0, 0, 255)`.
- **`drawborder` (`[gfx+0x2754]`)**: Adds a **2px `slot 7` outline** around black skew panels ONLY on:
  - Stage Select cursors `5` (`HEXAGONER`, `0x44d242`) and `2` (`HYPER HEXAGONER` unlocked, `0x44d071`)
  - Game Over when `stage == 1` (`HEXAGONER` / `HYPER HEXAGONER`, `0x44cd18`).

### 3.2 In-Game HUD (`gamemode >= 0 && death_timer == 0.0`)

Only **TWO** corner boxes exist during active gameplay (both pure opaque black `drawguipoly` trapezoids anchored at `y = 0`, height `30px` `[gfx+0x6c]` / `34px`, slanted inward at bottom edge):

1. **Top-Left Corner Box (`drawgui_shapes` @ `0x44b6a0..0x44b748`, `0x44c4f5..0x44c605`; `drawgui_text` @ `0x44fe55..0x450050`, `0x452b29..0x452c52`, `0x4558f1`, `0x4551c0`):**
   - **Normal state (`current_rank <= 4`, i.e., `< 60s`)**: Displays **current rank name** via `getlevel(rank_milestone_reached)`: `"POINT"`, `"LINE"`, `"TRIANGLE"`, `"SQUARE"`, `"PENTAGON"` in white `(255,255,255)`. (Does **NOT** display `BEST` or `NEXT LEVEL AT` during gameplay under 60s!)
   - **Post-60s state (`current_rank >= 5`)**:
     - If `score == best[stage]`: displays **`"NEW RECORD"`** (`precache[2]`, `0x44c541`, `0x452b74`).
     - Else: displays **`"BEST: MM:SS"`** (`precache[3]`, `0x4551e3`).
   - **Rank-up animation (`levelup_banner_timer > 0`)**: Top-left box expands/slides (`hud_slide_anim` starts at `30.0f`, decays `-3.0*delta/frame` in `updatevisualeffects` @ `0x44163a`), showing **`"LEVEL UP"`** + new rank (`"LINE"`..`"HEXAGON"`) in white `(255,255,255)`.
   - **New record flash (`new_record_banner_timer > 0`, set to `45.0f`)**: Displays **`"NEW RECORD"`** in white `(255,255,255)`.

2. **Top-Right Corner Box (`drawgui_shapes` @ `0x44b7fb..0x44b8a8`, `0x44c140`; `drawgui_text` @ `0x450095..0x45020a`, `0x451280..0x451772`):**
   - **Normal mode (`hyper == 0`)**: Slanted black box in top-right (`y = 0`, width adapts to digit count `[gfx+0x98/0xa4]`).
     - Small label **`"TIME"`** (`rprint`, white `(255,255,255)`).
     - Large seconds (`rbigprint`, `scale=2`, `(255,255,255)`) + small **`":CC"`** centiseconds (`print`, `scale=1`, `(255,255,255)`).
   - **Hyper mode (`hyper == 1`)**: A second slanted black box extends to the left of `TIME` (`0x44b828..0x44b858`) displaying **`"HYPER MODE"`** (`rprint`, white `(255,255,255)`), followed by the `TIME` + `SS:CC` box on the far right (`0x44b85d..0x44b8a3`).

### 3.3 Exact Frame-by-Frame Death Sequence (`death_timer > 0`)

| Frame (60 fps) | Time | Exact Behavior & Addresses |
|---|---|---|
| **`t = 0` (Crash)** | `0.00s` | `gamelogic` (`0x471598..0x471607`): `music.fadeout()` (46f linear `vol = t/45`), `playef(4)` (`die.ogg`), `death_timer = 1.0f`, **`flashlight_timer = 5.0f`**, **`death_wall_speed = 0.0f`** (all walls freeze dead in place immediately). |
| **`t = 1..5`** | `0.02..0.08s` | `flashlight()` overwrites all 9 palette slots to pure white `(255,255,255)` for 5 frames; `gamerender` (`0x47933f`) skips `drawgui_shapes` and `drawgui_text` while `flashlight_timer > 0`. |
| **`t = 1..100`** | `0.02..1.67s` | `death_timer` increments `+delta` up to `100.0f`. `gamerender` (`0x4791bf..0x4791f1`) calls `updatepal(255 - help.glow)` (`help.glow` oscillates `2..62` at `2*delta/frame`, giving the subtle pulsing tint). **Player Shockwave Ring** renders every frame (see below). |
| **`t = 10`** | `0.17s` | `gamelogic` (`0x470ed5..0x470fa8` → `0x4728be`): `playef(2)` (`gameover.ogg` — unless tutorial / won / arcade name entry), `savescore()` if `score == best`, leaderboard/achievement report. |
| **`t >= 40`** | `0.67s` | `gamelogic` (`0x4717a9` → `0x472519`): calls `seekangle(0)` every frame to smoothly flatten 3D camera tilt `rot_y → 0°`. |
| **`t >= 60`** | `1.00s` | `gamelogic` (`0x470fb0` → `0x471c65..0x471db6`): **`center_r` expands `+20/frame`** (`40 → 320`, 14 frames = 233ms); **`death_wall_speed = -40.0f`** (`0x471c68`) so all walls fly outward off-screen at `+40` world px/frame (`dist += 200*delta`). In `transformscene`, when `center_r > 250`, camera adds `z += 4 * (center_r - 250)` (zooms out up to `+280`). |
| **`t = 68` (`center_r >= 200`)** | `1.13s` | If `win_flag > 0` (or arcade high score), plays **`playef(14)`** (`wonderful.ogg`) once (`0x471cbe`). If `win_flag == 3`, triggers `secretending()`. |
| **`t = 73` (`center_r >= 300`)** | `1.22s` | **Game Over overlay appears!** Both `drawgui_shapes` (`0x44b5aa`, `cmp center_r, 0x12b`) and `drawgui_text` (`0x44f07f`) gate Game Over drawing on `center_r >= 300`. Panels slide in via `ui_slide` (`[game+0x5458]`). |
| **`t = 74` (`center_r > 320`)** | `1.23s` | `center_r` clamped to `320`, `rot_mode = 1` (gentle `+1°/frame` spin), `music.stop()` (`0x471d0f`). If `sides <= 5 && morph_state == 0`, sets `morph_state = 4` (`0x4717b6`) to smoothly morph polygon back to 6 sides. |
| **Retry pressed** | — | Requires `center_r == 320` (`0x46d527`). Resets `death_timer = 0`, plays `music.play(1/2/3)` + `begin.ogg` + `start.ogg`; `center_r` shrinks **`-20/frame`** (`320 → 40`, 14 frames = 233ms, `0x4719c2`). |

**Exact Player Death Shockwave Ring Geometry (`compose3dframe` @ `0x4623e4..0x4629dc`, `draw3dscene` @ `0x4673bf..0x467467`):**
- **Flat 2D (`z = 0.0` for all 6 vertices `+6..+11`)** — NOT a 3D prism!
- Centered at the player's world position `(px, py, 0)` with the same triangle orientation (`tri_ang0`, `+120°`, `+240°`):
  - **Outer triangle (`v6, v7, v8`)**: `r_out = fmod(death_timer, 15.0) + 10.0` (expands `10.0 → 25.0` every 15 frames = 0.25s)
  - **Inner triangle (`v9, v10, v11`)**: `r_in = fmod(death_timer, 15.0) + 2.0` (expands `2.0 → 17.0` every 15 frames = 0.25s)
- Rendered in `draw3dscene` as **3 quads**: `(v6, v7, v10, v9)`, `(v7, v8, v11, v10)`, `(v8, v6, v9, v11)` in **palette `slot 7`** (an 8-world-unit-thick hollow expanding triangular ring), followed by the player triangle (`slot 5`, `z=0`) and player shadow (`slot 7`, `z=-6`).

### 3.4 Exact Game Over Overlay Layout (`death_timer > 0 && center_r >= 300`)

**CRITICAL:** There is **NO `"GAME OVER"` banner text anywhere** in `drawgui_text`! Instead, the Game Over screen consists of opaque black skewed panels (with 2px `slot 7` border on Hexagoner/Hyper Hexagoner) arranged around the large rotating center hexagon (`center_r = 320`):

- **Top-Left Corner Tab**: Black skewed tab (`drawskewpoly_center_button`, `0x44cce8`) with `"+0x5500"` (`"TAB - HIGH SCORES"` / `"Y - HIGH SCORES"`), white `(255,255,255)` (`0x44f52b`).
- **Top-Right Corner Tab**: Black skewed tab (`drawskewpoly_left`) with `"+0x54b8"` (`"ESC - STAGE SELECT"` / `"B - STAGE SELECT"`), white `(255,255,255)` (`0x44fd37`).
- **Left-Side Stacked Slanted Panels (`drawskewpoly_left`, `0x44bb48`, `0x44bc2d`, `0x44be5b`, `0x44bec9`; `drawgui_text` @ `0x44f907..0x44fbd6`, `0x451a83..0x451fc3`):**
  - If `win_flag > 0`: top banner **`"CONGRATULATIONS"`** (`0x44f0ed`), **`"LEVEL COMPLETE"`** (`0x451a83`) or **`"GAME COMPLETE"`** (`0x451f7c`), and **`"X/6 SIDES COMPLETE"`** (`0x451b82`).
  - **Rank Panel**: **`"LEVEL X"`** (`bigprint`, `scale=2`, white `(255,255,255)`) + rank name (`"POINT"` / `"LINE"` / `"TRIANGLE"` / `"SQUARE"` / `"PENTAGON"` / `"HEXAGON"`, `rprint`, white `(255,255,255)`) + rotating rank polygon icon via **`drawlevel()`** (`0x44ca9d`, `0x44cd59`).
  - **Progress Panel**:
    - If `current_rank <= 4`: **`"NEXT LEVEL AT"`** + **`rankuptime(current_rank)`** (`"10 SECONDS"`, `"20 SECONDS"`, `"30 SECONDS"`, `"45 SECONDS"`, `"60 SECONDS"`) in white `(255,255,255)` (`0x451e0b..0x451f03`).
    - If `current_rank >= 5`: **`"STAGE COMPLETE"`** in white `(255,255,255)` (`0x44fb4b`).
- **Right-Side Stacked Slanted Panels (`drawgui_text` @ `0x44f63a..0x44f8dc`, `0x4512d0..0x45156d`, `0x45c8fb`):**
  - **Run Time Panel**: **`"LAST"`** (white `(255,255,255)`) + large seconds (`rbigprint`, `scale=2`) + **`":CC"`** (`print`, `scale=1`) in off-white **`RGB(215, 215, 215)` (`0xd7`)** (`0x44f6d7..0x44f80a`).
  - **Best Time Panel**:
    - If `score == best[stage]` (`0x4512f2` → `0x45c8fb`): displays **`"NEW RECORD"`** (`0x45c904`, white `(255,255,255)`) (or `"NEW HIGH SCORE"` in arcade mode, `0x44f878`).
    - Else (`0x451374..0x45156d`): displays **`"BEST"`** (white `(255,255,255)`) + large seconds (`rbigprint`, `scale=2`) + **`":CC"`** in **`RGB(215, 215, 215)` (`0xd7`)**.
- **Bottom-Center Prompt (`drawgui_shapes` @ `0x44caaf..0x44cb50`; `drawgui_text` @ `0x451830..0x4518e6`):**
  - Centered black skewed bar (`drawskewpoly_center`) with `"+0x54d8"` (`"PRESS SPACE TO RETRY"` / `"PRESS A TO RETRY"`), or `"+0x54d0"` (`"PRESS SPACE TO CONTINUE"`) when advancing after win, in white `(255,255,255)`.

---

## 4. Exact Hexagon ↔ Pentagon ↔ Square Morph Formula

### 4.1 Triggers (`gamelogic` @ `0x471b6b..0x471bd6`)
When a sentinel wall's distance reaches `dist <= 0`:
- `lane == 20` → `morph_state = 1` (morph **DOWN**: `6 → 5` or `5 → 4`)
- `lane == 21` → `morph_state = 2` (morph **UP**: `4 → 5` or `5 → 6`)
- On death (`center_r > 320` and `sides <= 5` and `morph_state == 0`, `0x4717b6`): `morph_state = 4` (silent morph UP back to `6`).

### 4.2 Per-Frame `side_shrink` Interpolation (`updatevisualeffects` @ `0x4417e1..0x441d22`)
`side_shrink` (`double` at `gameclass+0x150`) animates linearly over **10 frames (0.167s at 60 fps)**:

```cpp
// Rate: 0.1 * delta per frame (60fps -> 10 frames total)
if (morph_state == 1) {                     // Morph DOWN (e.g. 6->5 or 5->4)
    morph_cooldown = 20.0f;                 // [game+0x5408]
    side_shrink += 0.1 * delta;
    if (side_shrink >= 1.0) {
        side_shrink = 0.0;
        sides -= 1;
        morph_state = 0;
    }
} else if (morph_state == 2) {              // Morph UP init (e.g. 4->5 or 5->6)
    morph_cooldown = 20.0f;
    if (sides > 5) {
        morph_state = 0;
    } else {
        sides += 1;                         // Increment sides IMMEDIATELY
        side_shrink = 1.0;                  // Start collapsed at 0 degrees
        morph_state = 3;
    }
} else if (morph_state == 3) {              // Morph UP animation
    morph_cooldown = 20.0f;
    side_shrink -= 0.1 * delta;
    if (side_shrink <= 0.0) {
        side_shrink = 0.0;
        morph_state = 0;
    }
}
// morph_state == 4 and 5 are identical to 2 and 3, except they do not set morph_cooldown.
```

### 4.3 Vertex & Wall Angle Mapping (`compose3dframe` @ `0x461db8..0x462f78`)

1. **Effective sector angle (integer truncated!)**:
   ```cpp
   side_angle = (int)(360.0 / ((double)sides - side_shrink));  // [game+0x15c]
   ```
   - Example `6 → 5`: `sides = 6`, `side_shrink` goes `0.0 → 1.0`, so `side_angle` grows smoothly `60° → 72°`!
   - The first `sides - 1` sectors each span `side_angle` degrees.
   - The **last sector** (between vertex `sides - 1` and vertex `0`) automatically spans the remainder `360 - (sides - 1) * side_angle`, shrinking smoothly from `60° → 0°` (morph down) or opening smoothly from `0° → 60°` (morph up).

2. **Polygon & background rings (`0..sides-1`, `6..6+sides-1`, `12..12+sides-1`, `18..18+sides-1`)**:
   - Start at `ang = (int)board_rot` (`+ side_angle` when `hyper_bg_swap == 1` on background rings, `0x461d9a`/`0x462f7d`).
   - Vertex `i` is placed at `(ang + i * side_angle) % 360`.

3. **Wall vertices for lane `i` (`0x462a28..0x462d70`)**:
   - Skip wall if `lane >= sides`.
   - `ang_start = ((int)board_rot + lane * side_angle) % 360`
   - **CRITICAL CLAMP (`0x462ad4` → `0x462d60`)**:
     ```cpp
     if (lane == sides - 1) {
         ang_end = (int)board_rot;                     // Clamp to vertex 0!
     } else {
         ang_end = (ang_start + side_angle) % 360;
     }
     ```
     This ensures walls in the collapsing/expanding last lane pinch cleanly to vertex `0` without ever overshooting or overlapping lane `0`!
   - Outer spoke adds `+0.3°` seam overlap (`(ang_end * 10 + 3) % 3600` in tenth-degree lookup table).

### 4.4 How the 3rd Background Wedge (`slot 8`) Appears / Disappears (`draw3dscene` @ `0x467490..0x4678d9`)

**There is NO color interpolation or alpha fade on `slot 8`!** It is purely switched by integer `sides == 5`, and visual smoothness comes from the collapsing/expanding last sector geometry:
- **`sides == 6`**: Screen cleared to `slot 0`; wedges `1`, `3`, `5` drawn in `slot 1` (`(1,2,8,7)`, `(3,4,10,9)`, `(5,0,6,11)`).
- **`sides == 5`**: Screen cleared to `slot 0`; wedges `1`, `3` drawn in `slot 1`; **wedge `4` (`(pt4, pt0, pt6, pt10)`) drawn in `slot 8`** (`(slot 0 + slot 1) / 2` in `autopal` palettes).
- **`sides == 4`**: Screen cleared to `slot 0`; wedges `1`, `3` drawn in `slot 1` (`(1,2,8,7)`, `(3,0,6,9)`).

What happens across each transition:
- **`5 → 4`**: `sides` stays `5` during `side_shrink: 0 → 1`, so wedge `4` (`slot 8`) physically narrows from `72°` down to `0°` and vanishes cleanly on the exact frame `sides` becomes `4`.
- **`4 → 5`**: `sides` immediately becomes `5` with `side_shrink = 1.0`, so wedge `4` (`slot 8`) opens smoothly from `0°` to `72°`.
- **`6 → 5`**: `sides` stays `6` during `side_shrink: 0 → 1`, so wedge `5` (`slot 1`) narrows `60° → 0°` and vanishes; on the frame `sides` flips to `5`, wedge `4` switches from `slot 0` to `slot 8` (intermediate shade between `slot 0` and `slot 1`, avoiding two adjacent `slot 0` wedges).
- **`5 → 6`**: `sides` immediately becomes `6` with `side_shrink = 1.0`; wedge `4` returns to `slot 0` as wedge `5` (`slot 1`) opens smoothly from `0°` to `60°`.
