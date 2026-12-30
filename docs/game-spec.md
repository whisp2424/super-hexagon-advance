# Super Hexagon Technical Specification

Reverse-engineered (read-only) from the local unstripped Linux x86-64 binary:
`~/.local/share/Steam/steamapps/common/Super Hexagon/SuperHexagon`
(ELF 64-bit LSB, BuildID `2fc0d42e8a4faf6507f27108c4c356208e29508b`).

All gameplay units assume the game's nominal **60 fps** frame step (`expectedFrameDelta = 1.0` at 60 Hz; variable frame rates scale increments by `expectedFrameDelta`).

---

## 1. Palette System & RGB Values (`graphicsclass::setpal`)

### Palette Slot Roles

Confirmed from `graphicsclass::draw3dscene(gameclass&)` (`0x467230`) and `graphicsclass::draw3dtriangle` (`0x466b00`), which reads `(cur_r[slot], cur_g[slot], cur_b[slot])` at struct offsets `+0x26d0`, `+0x26f8`, `+0x2720`:

| Slot | Role |
|---:|---|
| `0` | Background wedge A (even radial sectors, clear color) |
| `1` | Background wedge B (odd radial sectors) |
| `2` | Wall fill (even wall index) & center polygon border |
| `3` | Wall fill (odd wall index) |
| `4` | Player triangle alternate fill (stages 1 & 4 during ending/state `-2`) |
| `5` | Player triangle primary fill |
| `6` | Highlighted lane wall (even wall index, sector containing player) |
| `7` | Highlighted lane wall (odd wall index) & player triangle 3D shadow/side |
| `8` | 3rd background wedge shade (used on 5-sided pentagon so adjacent wedges differ) |

### Palette Interpolation Helpers

- **`autopal(bool include_67)`** (`0x464580`): given base `slot 0` (`bg`) and `slot 2` (`fg`), derives both `start` and `end`:
  - `slot[1] = clamp255(int(slot[0] * 1.5))`
  - `slot[3] = int(slot[2] * 0.88)`
  - `slot[4] = int(slot[2] * 0.64)`
  - `slot[5] = int(slot[2] * 0.37)`
  - if `include_67`: `slot[6] = clamp255(int(slot[2] * 1.84))`, `slot[7] = clamp255(int(slot[2] * 1.4))`
  - `slot[8] = clamp255((slot[0] + slot[1]) / 2)`
- **`brightendpal()`** (`0x464e60`): sets `end[i] = clamp255(start[i] * 2)` for `i = 0..7`.
- **`setcurrentpal(slot, t)`** (`0x464450`): linear blend using fixed denominator `128` (`imul` by magic `0x80808081` → `sar 7` ≈ `/127`..`/128` integer division): `cur = start + ((end - start) * t) / 127`. `updatepal(t)` updates slots `0..8`.

### Complete Palette Table (`setpal(int id, bool apply)`)

Values are `(r, g, b)` in `0..255`.

#### Sweeping / `autopal` Palettes (`0..4`)

| ID | Usage | Phase | 0 (bgA) | 1 (bgB) | 2 (wallE) | 3 (wallO) | 4 (alt) | 5 (player) | 6 (hiE) | 7 (hiO) | 8 (pentBg) |
|---:|---|---|---|---|---|---|---|---|---|---|---|
| `0` | **HEXAGON** (stage 0 normal) | start | `(71,17,5)` | `(106,25,7)` | `(193,17,30)` | `(169,14,26)` | `(123,10,19)` | `(71,6,11)` | `(255,31,55)` | `(224,27,48)` | `(88,21,6)` |
| `0` | | end | `(61,51,6)` | `(91,76,9)` | `(215,189,17)` | `(189,166,14)` | `(137,120,10)` | `(79,69,6)` | `(255,255,31)` | `(224,224,27)` | `(76,63,7)` |
| `1` | Secondary/flash cycle (`changepal` in gamelogic) | start | `(68,0,67)` | `(102,0,100)` | `(186,15,181)` | `(163,13,159)` | `(119,9,115)` | `(68,5,66)` | `(211,18,203)` | `(185,15,178)` | `(85,0,83)` |
| `1` | | end | `(71,9,5)` | `(106,13,7)` | `(201,71,57)` | `(176,62,50)` | `(128,45,36)` | `(74,26,21)` | `(255,83,94)` | `(224,73,82)` | `(88,11,6)` |
| `2` | Dark gray cycle (`autopal(true)`) | start=end | `(16,16,16)` | `(24,24,24)` | `(128,128,128)` | `(112,112,112)` | `(81,81,81)` | `(47,47,47)` | `(235,235,235)` | `(179,179,179)` | `(20,20,20)` |
| `3` | **HYPER HEXAGON** (also stage 0 @ 60s) | start | `(0,69,68)` | `(0,103,102)` | `(15,186,186)` | `(13,163,163)` | `(9,119,119)` | `(5,68,68)` | `(18,209,211)` | `(15,183,185)` | `(0,86,85)` |
| `3` | | end | `(7,5,71)` | `(10,7,106)` | `(67,57,201)` | `(58,50,176)` | `(42,36,128)` | `(24,21,74)` | `(83,100,255)` | `(73,88,224)` | `(8,6,88)` |
| `4` | Red→Yellow variant (uncertain trigger; not directly seen in `gameinput` start) | start | `(62,0,0)` | `(93,0,0)` | `(226,25,17)` | `(198,22,14)` | `(144,16,10)` | `(83,9,6)` | `(255,46,31)` | `(224,40,27)` | `(77,0,0)` |
| `4` | | end | `(61,51,6)` | `(91,76,9)` | `(226,226,17)` | `(198,198,14)` | `(144,144,10)` | `(83,83,6)` | `(255,255,31)` | `(224,224,27)` | `(76,63,7)` |

#### Static / Special Palettes (`5..15, 30, 100, 101, 1000, default`)

| ID | Usage | 0 (bgA) | 1 (bgB) | 2 (wallE) | 3 (wallO) | 4 (alt) | 5 (player) | 6 (hiE) | 7 (hiO) | 8 (pentBg) | Notes |
|---:|---|---|---|---|---|---|---|---|---|---|---|
| `5` | **HEXAGONER** (stage 1 normal) | `(0,0,0)` | `(40,20,0)` | `(255,128,0)` | `(255,128,0)` | `(255,128,0)` | `(64,32,0)` | `(255,128,0)` | `(255,128,0)` | `(0,0,0)` | Static (`end=start`) |
| `6` | **HYPER HEXAGONER** | `(0,0,0)` | `(40,20,0)` | `(255,128,0)` | `(255,128,0)` | `(255,128,0)` | `(64,32,0)` | `(255,128,0)` | `(255,128,0)` | `(0,0,0)` | Same RGB as `5`; cycles with `7` |
| `7` | **HEXAGONER** inverted/flash | `(255,128,0)` | `(191,144,0)` | `(40,20,0)` | `(40,20,0)` | `(40,20,0)` | `(255,128,0)` | `(64,32,0)` | `(64,32,0)` | `(255,128,0)` | Static (`end=start`) |
| `9` | **HYPER HEXAGONEST** | `(76,76,76)` | `(96,96,96)` | `(242,242,242)` | `(242,242,242)` | `(164,164,164)` | `(242,242,242)` | `(242,242,242)` | `(242,242,242)` | `(242,242,242)` | `brightendpal()` → end `min(255, 2*c)` (`152, 192, 255`) |
| `10` | **HEXAGONEST** cycle 0 (green) | `(11,82,0)` | `(17,99,0)` | `(70,249,16)` | `(70,249,16)` | `(31,166,0)` | `(70,249,16)` | `(70,249,16)` | `(70,249,16)` | `(70,249,16)` | Static (`end=start`) |
| `11` | **HEXAGONEST** cycle 1 (purple) | `(24,0,82)` | `(34,0,99)` | `(109,16,249)` | `(109,16,249)` | `(59,0,166)` | `(109,16,249)` | `(109,16,249)` | `(109,16,249)` | `(109,16,249)` | Static (`end=start`) |
| `12` | **HEXAGONEST** cycle 2 (red-orange) | `(82,11,0)` | `(99,17,0)` | `(249,70,16)` | `(249,70,16)` | `(166,31,0)` | `(249,70,16)` | `(249,70,16)` | `(249,70,16)` | `(249,70,16)` | Static (`end=start`) |
| `13` | **HEXAGONEST** cycle 3 (cyan) | `(0,78,82)` | `(0,89,99)` | `(16,215,249)` | `(16,215,249)` | `(0,148,166)` | `(16,215,249)` | `(16,215,249)` | `(16,215,249)` | `(16,215,249)` | Static (`end=start`) |
| `14` | **HEXAGONEST** cycle 4 (magenta) | `(82,0,78)` | `(99,0,89)` | `(249,16,215)` | `(249,16,215)` | `(166,0,148)` | `(249,16,215)` | `(249,16,215)` | `(249,16,215)` | `(249,16,215)` | Static (`end=start`) |
| `15` | **HEXAGONEST** cycle 5 (yellow) | `(82,76,0)` | `(98,96,0)` | `(242,249,16)` | `(242,249,16)` | `(165,163,0)` | `(242,249,16)` | `(242,249,16)` | `(242,249,16)` | `(242,249,16)` | Static (`end=start`) |
| `30` | **Secret Ending** | `(0,0,0)` | `(0,0,0)` | `(255,255,255)` | `(255,255,255)` | `(255,255,255)` | `(255,255,255)` | `(255,255,255)` | `(255,255,255)` | `(255,255,255)` | Pure white on black |
| `100` | Menu (unlocked) | `(38,38,38)` | `(48,48,48)` | `(121,121,121)` | `(121,121,121)` | `(82,82,82)` | `(64,64,64)` | `(121,121,121)` | `(121,121,121)` | `(121,121,121)` | Menu neutral gray |
| `101` | Menu (locked/warning) | `(38,7,7)` | `(48,9,9)` | `(121,24,24)` | `(121,24,24)` | `(82,16,16)` | `(64,6,6)` | `(121,24,24)` | `(121,24,24)` | `(121,24,24)` | Menu dark red |
| `1000` | Freeze palette | — | — | — | — | — | — | — | — | — | Copies `cur[0..7]` → `start[0..7]` |
| `default` / `8` | Fallback | start `(32,32,0)` | `(48,48,0)` | `(255,255,0)` | `(225,225,0)` | `(164,164,0)` | `(96,96,0)` | `(255,255,0)` | `(255,255,0)` | `(40,40,0)` | end has G=0 (yellow → red) |

---

## 2. Stage Definitions (Stages 0..5 + Secret Ending)

Internally the binary stores `base_stage = [game+0x540c]` (`0, 1, 2`) and `hyper = [game+0x5460]` (`bool`), forming 6 playable stages (`gameclass::stagename(int)` at `0x4433a0`).

| Menu Index | `base_stage` / `hyper` | Display Name | Difficulty Text (`drawgui_text`) | Music Track | Start Palette | Player Ang. Speed (`deg/frame`) | Initial Wall Speed (units/frame) | Initial Rotation Mode (`0x28e8`) | Special Mechanics |
|---:|---|---|---|---:|---:|---:|---:|---|---|
| `0` | `0`, `false` | `HEXAGON` | `HARD` | `1` (`music1.dat`) | `0` | `7` (`420°/s`) | `~22..24` (ramps to `28`, `33` after 60s) | random `0` or `1` (`±1°/f`) | Morphs 6↔5↔4 via sentinel lanes `20`/`21`; switches to pal `3` after 60s (`3600` frames) |
| `1` | `1`, `false` | `HEXAGONER` | `HARDER` | `2` (`music2.dat`) | `5` | `7` (`420°/s`) | `20`→`33` (stage 1 ramp) | random `0..1`→faster | Static orange/black pal `5`, alternates/flashes with inverted pal `7`; camera `otisrotate` tilt active |
| `2` | `2`, `false` | `HEXAGONEST` | `HARDEST` | `3` (`music3.dat`) | `10` | `9` (`540°/s`) | `40` (`0x42200000`) | random `2` or `3` (`±2°/f`) | Cycles palettes `10..15` (green→purple→red→cyan→magenta→yellow); starts at higher tilt/rotation |
| `3` | `0`, `true` | `HYPER HEXAGON` | `HARDESTER` | `1` (`music1.dat`) | `3` | `7` (`420°/s`) | `33` (`0x42040000`) | random `4` or `5` (`±3°/f`) | Calls `restarthyper()`; unlocked by beating Stage 0 (`60s` / `3600` frames) |
| `4` | `1`, `true` | `HYPER HEXAGONER` | `HARDESTEST` | `2` (`music2.dat`) | `6` | `7` (`420°/s`) | `33` (`0x42040000`) | random `4` or `5` (`±3°/f`) | `changetostage(1)` sets `pal 6`, `speed 33`, `player_speed 7`; unlocked by beating Stage 1 (`60s`) |
| `5` | `2`, `true` | `HYPER HEXAGONEST` | `HARDESTESTEST` | `3` (`music3.dat`) | `9` | `9` (`540°/s`) | `40` (`0x42200000`) | random `4` or `5` (`±3°/f`) | `changetostage(0)` sets `pal 9`, `speed 40`, `player_speed 9`; unlocked by beating Stage 2 (`60s`) |
| Ending | `secretending()` | — | `GAME COMPLETE` | `5` (`music5.dat`) | `30` | `9` | ramped `5`→`45` in script | scripted (`otisrotate` + `seekangle(30)`) | Triggered on beating Stage 5 (`HYPER HEXAGONEST`, `60s`); sets `player_angle=0`, white-on-black tunnel |

*Uncertain / note*: Exact mapping of `music4.dat` (length `77,000 ms`) was not directly triggered from the 6 main stage starts in `gameinput.asm` (`music1..3.dat` are stages 0..2, `music5.dat` is `secretending`). `music0.dat` exists in `data/music/` (valid Ogg Vorbis header) but is **not loaded** by `musicclass::loadmusic()`.

*Unlock logic (`gameclass::winlevel()` at `0x446e20`)*:
- Completing any normal stage `0..2` (`time >= 3600` frames = `60.0s`) sets `won_normal[stage] = 1` (`[game+0x5418 + stage*4]`), unlocking its corresponding Hyper mode.
- Completing Stage `2` (`HEXAGONEST`) normal additionally sets `[game+0x5454] = 1`.
- Completing Stage `2` (`HYPER HEXAGONEST`) hyper triggers `secretending` (`win_flag = 3`).

### Rotation & Tilt Modes

**Board rotation (`[game+0x28e8]`, updated in `gameclass::updatevisualeffects` at `0x4415d0`):**

| Mode | Rotation Speed (`deg/frame` @ 60 fps) | `deg/s` |
|---:|---:|---:|
| `0` | `-1.0` | `-60` |
| `1` | `+1.0` | `+60` |
| `2` | `-2.0` | `-120` |
| `3` | `+2.0` | `+120` |
| `4` | `-3.0` | `-180` |
| `5` | `+3.0` | `+180` |
| `6` | `-4.0` | `-240` |
| `7` | `+4.0` | `+240` |
| `8+` | Bounces within `±30°` at `4.0°/frame` | `±240` |

**Camera tilt / `otisrotate()` (`[game+0x5410]`, `0x420bc0`):**
- Modes `0, 1`: drifts toward `±10°` at `1.0°/frame` (`60°/s`).
- Modes `2..9`: drifts toward `±20°` at `1.0°/frame` (`60°/s`).
- Dynamic tilt oscillation (`[game+0x53f4]` driven by `[game+0x53ec]` states `0x14..0x19`): sweeps within `[-32°, +32°]` at `±2.0°/frame` (`120°/s`).

**Board speed (`[game+0x28c0]`) note:**
- Raw enemy distance decrements each frame by `wall_speed * 5.0 * expectedFrameDelta` (`47161b`: `mulsd 5.0`).
- Because rendered wall radii divide enemy distance by `5` (`compose3dframe`), `wall_speed` in **world pixels/frame** equals `[game+0x28c0]` directly!

---

## 3. Ranks & Level Times (`gameclass::getlevel` / `gameclass::rankuptime`)

Exact strings from `0x441100` (`getlevel`) and `0x4411e0` (`rankuptime`):

| Rank Index | `getlevel(rank)` | `rankuptime(rank)` | SFX Played on Rank-Up |
|---:|---|---|---|
| `0` | `POINT` | `10 SECONDS` | (start) |
| `1` | `LINE` | `20 SECONDS` | `rankup` (5) + `line` (6) |
| `2` | `TRIANGLE` | `30 SECONDS` | `rankup` (5) + `triangle` (7) |
| `3` | `SQUARE` | `45 SECONDS` | `rankup` (5) + `square` (8) |
| `4` | `PENTAGON` | `60 SECONDS` | `rankup` (5) + `pentagon` (9) |
| `5` | `HEXAGON` | `STAGE COMPLETE` | `rankup` (5) + `hexagon` (10) (or `awesome` (13) on win) |
| default | `POLYGON` | `""` | — |

---

## 4. Audio Mapping (`musicclass::loadmusic`, `play`, `playef`)

All `music*.dat` files are standard Ogg Vorbis (`OggS\x00\x02\x00\x00` header).

### Music Tracks (`[musicclass + 0x1d4e0 + id * 0x40]`)

| Track ID | File | Length (ms) | Random Start Offsets (ms) after 1st play | Notes |
|---:|---|---:|---|---|
| `0` | *(unloaded)* | `0` | — | `music0.dat` exists on disk but is not loaded |
| `1` | `music/music1.dat` | `189000` | `{27477, 80410, 110000, 0}` (`ofRandom(4)`) | Stage 0 & Hyper 0 |
| `2` | `music/music2.dat` | `145000` | `{29000, 44000, 44000, 57500, 29000, 44000, 44000, 57500, 0}` (`ofRandom(9)`) | Stage 1 & Hyper 1 |
| `3` | `music/music3.dat` | `161000` | `{0, 30000, 45000}` (`ofRandom(3)`) | Stage 2 & Hyper 2 |
| `4` | `music/music4.dat` | `77000` | `0` | Loaded; track 4 play call seen in `gamelogic` ending/transition |
| `5` | `music/music5.dat` | `162000` | `0` | Secret ending |

### Sound Effects (`[musicclass + 0x1d660 + id * 0x40]`)

| SFX ID | File | Observed Triggers (`playef(id)`) |
|---:|---|---|
| `0` | `sounds/begin.ogg` | Stage start (`gameinput`, paired with `3`) |
| `1` | `sounds/excellent.ogg` | High score / milestone (`gamelogic`) |
| `2` | `sounds/gameover.ogg` | Game over screen (`gamelogic`) |
| `3` | `sounds/start.ogg` | Stage start, `changetostage`, `secretending` |
| `4` | `sounds/die.ogg` | Player crash/death (`gamelogic`) |
| `5` | `sounds/rankup.ogg` | Every rank-up (`gamelogic`, paired with `6..10` or `13`) |
| `6` | `sounds/line.ogg` | Rank 1 (`LINE`) |
| `7` | `sounds/triangle.ogg` | Rank 2 (`TRIANGLE`) |
| `8` | `sounds/square.ogg` | Rank 3 (`SQUARE`) |
| `9` | `sounds/pentagon.ogg` | Rank 4 (`PENTAGON`) |
| `10` | `sounds/hexagon.ogg` | Rank 5 (`HEXAGON`) |
| `11` | `sounds/menuselect.ogg` | Menu cursor move / locked item buzz (`generickeypoll`, `gameinput`) |
| `12` | `sounds/menuchoose.ogg` | Menu confirm / enter (`gameinput`) |
| `13` | `sounds/awesome.ogg` | `changetostage`, stage win (`gamelogic`) |
| `14` | `sounds/wonderful.ogg` | Special milestone / ending (`gamelogic`) |
| `15` | `sounds/superhexagon.ogg` | Title / Hyper Hexagonest completion (`gamelogic`) |

---

## 5. Core Geometry, Physics & 3D Transform

### World Geometry (`graphicsclass::compose3dframe`, `0x461d80`)

- **Center polygon sides (`[game+0xfc]`):** `6` (default), morphs smoothly between `6`, `5`, `4` using `side_angle = int(360.0 / (sides - side_shrink))` where `side_shrink` (`[game+0x150]`) eases at `0.1 / frame`.
- **Center polygon radius (`[game+0xf4]`):** **`40`** world units (default constructor `0x28`), expanded by beat pulse `[game+0x2910]`.
- **Center border thickness (`[game+0x100]`):** **`6`** world units (`r_inner = 40 + beat - 6`).
- **Background wedge radius:** **`20000.0`** world units.
- **Player orbit radius:** **`center_r + beat + 14.0`** (`54.0 + beat`).
- **Player triangle size:** Equilateral triangle centered on orbit point, **vertex radius = `8.0`** units, vertices separated by `120°`, oriented at `player_angle - 4.0 * player_lean` (where `player_lean` `[game+0x28e4]` ramps from `0` to `±10` at `±1.0/frame`, i.e., up to `±40°` banking).
- **Enemy (wall) struct (`[game+0x168]`, 500 slots, stride `0x14` = 20 bytes):**
  - `+0x00`: `int lane` (`0..sides-1`, or sentinel `20, 21, 22`)
  - `+0x04`: `int dist` (raw integer; divided by `5` for rendering)
  - `+0x08`: `int thickness` (raw integer; divided by `5` for rendering; typical wall = `200` raw = **`40` world units**)
  - `+0x0c`: `int speed` (typically `0`)
  - `+0x10`: `bool active`
- **Wall spawn distance:** base **`4000`** raw (`800` world units from center edge) + `wave_delay` (`[game+0x28c4]`).
- **Wall inner/outer radius:**
  - `r_in = center_r + beat + (dist / 5)`
  - `r_out = r_in + (thickness / 5)`
- **Anti-seam overlap:** outer spoke angle adds **`+0.3°`** (`+3` in `0.1°` LUT units, wrapped at `3600`) to prevent hairline gaps between adjacent walls.

### Beat Pulse (`superhex::gamelogic` `0x47119f..0x471280`)

- Audio energy envelope read from song beat buffer at `ms * 60 / 1000`, stored in `[game+0x2924]`.
- Target pulse magnitude = `abs([game+0x2924]) * 0.5` (on Stage 2 with ending flag, `20`; on state `-2`, `60`).
- Beat pulse `[game+0x2910]` snaps up immediately when `target > current`, then **decays linearly by `1.0 * expectedFrameDelta` per frame** (actually `2.0/frame` when above threshold before clamping to `0` at `47125c..471779`; exact double-decrement path occurs when `beat > 0` during active play).

### Collision & Side-Wall Deflection (`superhex::gamelogic` `0x471049..0x47136f`)

- Player lane = `int(player_angle / (360 / sides))`.
- For each active enemy in `player_lane` with `dist <= 150` (`0x96`, i.e. `30` world units from center edge — note player orbits at `14` units outside center):
  - **`hit_min = 145.0 - wall_speed`** (where `wall_speed` is `[game+0x28c0]`, e.g., `22..40`).
  - If `dist >= hit_min`: **LETHAL HIT** (`crash_flag = 1.0`, triggers `die.ogg` and crash animation).
  - Else if `thickness > 199` (`0xc7`) — i.e., player turned **sideways** into a wall whose front already passed: **DEFLECT / SLIDE** player back to `prev_angle` (`[game+0x28d4] = [game+0x28d8]`). Only kills if the *previous* lane also has a wall with `dist <= 150`.

### 3D Perspective & Tilt (`gameclass::transformscene`, `0x420e40`)

1. Rotate point around **Y axis** by `-rot_y` (`[game+0x53dc]`).
2. Rotate point around **X axis** by `tilt_x` (`[game+0x53f4]`, plus `[game+0x5410]` on stages 1 & 4).
3. Translate **Z** by:
   `z = base_z + (center_r > 250 ? 4*(center_r - 250) : 0) - 5*rot_y + zoom_out`
   - `base_z = 850` (default / 16:10), `680` (4:3), `1050` (widescreen).
   - `zoom_out` (`[game+0x53e8]`): `0..400`, ramps at `20/frame`.
   - Clamp `z = max(z, 0.1)`.
4. Project to screen:
   - `sx = cx + (x * fov_x) / z`
   - `sy = cy + (y * fov_y) / z`
   - Default `fov_x = 665.107`, `fov_y = 707.017`. Aspect-ratio modes (`initfov`, `0x41fa90`): `fov_x = (w/2) / 0.57735` (60° horizontal FOV), `fov_y = (h/2) / 0.339454` (16:10) or `(h/2) / 0.414225` (4:3).

---

## 6. Wave Pattern Catalog (`gameclass::generatewave`, `0x421bc0`)

41 distinct wave IDs are invoked from `superhex::gamelogic()`:
`90..95, 101..105, 107..113, 120, 121, 123, 125, 200..202, 205, 300..302, 400..403, 406, 407, 500..502, 600, 1000, 1001`.

Walls are spawned relative to base distance `4000` raw (`800` world units). Divide `d` and `t` by `5` for world pixels. Most standard thin bars use **`t = 200`** (`40` world units); thick bars use `300`, `400`, `600`, up to `5000`.

### Sentinel Lane Codes
- `lane = 20` (`d=0, t=1`): Morph polygon down (e.g., 6 → 5 → 4 sides).
- `lane = 21` (`d=0, t=1`): Morph polygon up (4 → 5 → 6 sides).
- `lane = 22` (`d=-1000, t=1`): Pattern event marker (e.g. camera/beat sync marker before rapid patterns; exact handler outside `cleanup` is uncertain).

### Representative Patterns (6-sided unless noted; `d` = offset from spawn, `t` = thickness, raw units)

| Wave ID | Pattern Name / Shape | Layout (with random base offset `0`) |
|---:|---|---|
| `95` | Intro Alternating Bars | `d=375: [0,3] (t=200)`, `d=1375: [0,2,4] (t=200)`, `d=2375: [0,2,4] (t=200)` (`timer=100`, `delay=375`) |
| `101` | Double C-Wall (Opposite Gaps) | `d=0: [0,1,2,4,5]`, `d=1200: [1,2,3,4,5]`, `d=2400: [0,1,2,4,5]` (`t=200`) |
| `102` | Alternating Triples + Gate | `d=0,1200,2400: [0,2,4]`, `d=600,1800: [1,3,5]` (`t=200`), then `d=3200: [1,4] (t=400)` |
| `103` | Double-Lane Tunnel (Alternating 2-Gaps) | Side rails `t=3520` + alternating pairs `[0,3],[1,4]` / `[2,5]` every `d=800` (`t=300`) |
| `104` | Twin Sweep C-Walls | Full 5-wall ring (`d=0`) + 4-wall sweeps (`d=1400: [0,1,2,3]`, `d=2800: [4,3,2,1]`, `t=200`) |
| `105` | Staircase / Spiral (CW) | Progressive thickness base (`t=200..1000`) + single bars stepping `L0→L1→L2→L3→L4` every `d=200` (`t=300`) |
| `107` | Symmetrical Funnel | `d=0: [1..5]` (thick side walls), narrowing to `d=1000: [0] (t=1800)`, `d=1400: [1,5] (t=1600)`, `d=2000: [2,4] (t=800)` |
| `108` | Diamond / Fork Corridor | `d=0: [1..5]`, `d=800: [0,1,5] (t=600/2400)`, `d=1000: [2,4]`, `d=1800: [3] (t=1000)`, `d=2000: [2,4]`, `d=2800: [1,5]` |
| `109` | Double Spiral (CW) | Opposite pairs stepping `+1` lane every `d=300` (`t=300`): `[0,3]→[1,4]→[2,5]→[3,0]→[4,1]` (18 walls) |
| `110` | Double Spiral (CCW) | Same as `109`, stepping `-1` lane every `d=300` |
| `111` | Pinball / Zig-Zag Corridor | Guard rails (`t=3200`) + alternating 3-wall bumpers `[1,2,3]` / `[5,0,1]` every `d=600` (`t=200`) |
| `112` | Fast 5-Wall Spiral (CW) | 6 consecutive 5-wall rings (`t=200`), gap shifts `+1` lane every `d=600` (30 walls) |
| `113` | Fast 5-Wall Spiral (CCW) | Same as `112`, gap shifts `-1` lane every `d=600` |
| `120` | Rotating 4-Wall / 2-Gap Ring (CW) | 6 rings every `d=600` (`t=200`): `[1,2,4,5]→[0,1,3,4]→[0,2,3,5]` repeating |
| `121` | Rotating 4-Wall / 2-Gap Ring (CCW) | Same as `120`, reversed rotation |
| `123` | Thick Chute + Alternating Wings | Guard rails (`t=5400`) + alternating 3-wall blocks `[2,3,4]` / `[1,2,3]` every `d=1200` |
| `125` | Oscillating 4-Wall Ring | 6 rings every `d=600` (`t=200`), gap oscillates CW then CCW |
| `200` | Single Half-Ring (3 walls) | `d=0: [0,2,4] (t=200)` |
| `201` | Thick Half-Ring | `d=0: [0,2,4] (t=400)` |
| `202` | Double Opposite Pairs | `d=0,400: [0,3] (t=200)` |
| `205` | Single Opposite Pair | `d=0: [0,3] (t=200)` |
| `300..302` | Double-Row 2-Wall Barriers | Two rows at `d=0, 400 (t=200)` with random 2-lane positions (used on 5/6-sided phases) |
| `400..403` | Morph Down (6→5→4) + Barrier | Sentinel `lane=20` at `d=0`, followed by 4-wall barrier at `d=800 (t=200)` |
| `406` | Morph Up + 4-Wall Tunnel | Sentinel `lane=21` at `d=0`, 3× `[0,1,2,3]` at `d=800,1200,1600 (t=200)` |
| `407` | Morph Up + 5-Wall Burst | Sentinel `lane=21` at `d=0`, 3× `[0,1,2,3,4]` at `d=800,1200,1600 (t=200)` |
| `500..502` | 4-Sided (Square) Patterns | Thick interlocking blocks (`500`), asymmetric staircase (`501`), alternating `[1]/[2]` slalom inside `[0,1]` tunnel (`502`) |
| `600` | Double Alternating Triples | `d=0,1200: [0,2,4] (t=400)` |
| `1000` | Solid Wall (Ending) | All 6 lanes, `t=5000` |
| `1001` | Closed Hex Ring | All 6 lanes, `t=200` |

### Note on Wave Emulation Accuracy
Wave IDs `90..95` fell through to the same base pattern in our static emulator when `rand_val = 0`, differing in `wave_delay` (`-700, -565, +50, -50, -50, +375`). Full randomized branches for every wave were not exhaustively enumerated; the layout above documents the exact deterministic base shape (`rand = 0`).

---

## 7. Items Marked Uncertain

- **`PAL 4` trigger:** Defined in `setpal(4)` (red→yellow `autopal`) but no direct stage-start callsite was found in `gameinput.asm`; likely unused or legacy.
- **`music4.dat` usage:** Loaded into music slot `4` (`77s`), appears in `gamelogic` at `0x4722ed` and `0x472d06` (likely credits/ending transition or post-game menu) but not on any of the 6 playable stages.
- **`lane = 22` sentinel:** Emitted at `d = -1000, t = 1` before waves `103, 104, 111, 112, 113`; exact consumer not traced beyond `cleanup`/`draw3dscene` ignoring `lane >= sides`.
- **Stage 0..2 `changetostage` vs `gamelogic` wall speed ramp:** Initial speeds (`22..24`, `33`, `40`) and caps (`28`, `33`, `45`) are exact; exact elapsed-time breakpoints for every intermediate speed bump in Stages 0..1 were only partially read.
