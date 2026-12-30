# Super Hexagon Polish Specification

Targeted read-only findings extracted from `~/.local/share/Steam/steamapps/common/Super Hexagon/SuperHexagon` (unstripped Linux x86-64 ELF, `objdump -d -C -M intel` + Python section/string annotator). Complements [game-spec.md](./game-spec.md).

All timings assume the nominal **60 fps** frame step (`expectedFrameDelta = 1.0` at 60 Hz).

---

## 1. Death Effect (`gamelogic` + `gamerender` + `compose3dframe` + `draw3dscene`)

### Struct Fields (relative to `superhex` / `gameclass`, where `game = superhex + 0x18`)
- `crash_flag`: `[superhex+0x546c]` (`[game+0x5454]`), set to `1` on collision.
- `death_timer`: `[superhex+0x104]` (`[game+0xec]`), float, `0` while alive, increments `1 → 100` after crash.
- `flashlight_timer`: `[superhex+0xe8]` (`[game+0xd0]`), float, counts down by `expectedFrameDelta`.
- `zoom` / pulse: `[superhex+0x28cc]` (`[game+0x28b4]`), float.
- `screen_shake` / offset: `[superhex+0x28e0]` (`[game+0x28c8]`), float (reset to `0` on crash, `-40.0` / `0xc2200000` at win/60s, `+100.0` / `0x42c80000` elsewhere).

### Exact Crash Sequence
1. **Trigger (`gamelogic` @ `0x471598..0x471607`)** when `death_timer == 0 && crash_flag == 1`:
   - If `[superhex+0x5575] == 0`: calls `musicclass::fadeout()`.
   - Calls `musicclass::playef(4)` → **`sounds/die.ogg`**.
   - Clears `crash_flag = 0`, `[superhex+0x2946] = 0`, `[superhex+0x28e0] = 0`.
   - Sets **`death_timer = 1.0f`**.
   - Sets **`flashlight_timer = 5.0f`** (5 frames ≈ **83 ms** @ 60 fps).
2. **White Flash (`gamerender` @ `0x4791f6..0x479210`, `flashlight` @ `0x46a970`)**:
   - While `flashlight_timer > 0`, `graphicsclass::flashlight()` overwrites **all 9 palette slots (`0..8`) with pure white `(255, 255, 255)`**.
   - `gamerender` also **skips `drawgui_shapes` and `drawgui_text`** while `flashlight_timer > 0` (`0x47933f..0x479348`), leaving only the solid white-flashed 3D scene.
3. **Palette Fade/Glow During Death (`gamerender` @ `0x4791bf..0x4791f5`, `helpclass::updateglow` @ `0x46ac40`)**:
   - While `death_timer > 0`, `gamerender` calls `updatepal(255 - help.glow)`.
   - `helpclass::updateglow(delta)` bounces `help.glow` (`[help+0x60]`) between **`2.0` and `62.0`** at `2 * delta` per frame, giving a subtle pulsing luminance shift on the frozen crash scene.
4. **3D Extruded Player Prism (`compose3dframe` @ `0x4623e5..0x4629dc`, `draw3dscene` @ `0x46735c..0x467467`)**:
   - While `death_timer == 0`: player triangle is drawn flat (`draw3dtriangle` in slot `5`, shadow in slot `7`).
   - While `death_timer > 0`: `compose3dframe` computes a tumbling/pulsing 3D prism using `superRemainderf(death_timer, 2)` and `superRemainderf(death_timer, 15) + 10` (`+6..+11` vertices). `draw3dscene` renders 3 extruded side quads (`draw3dquad` in **slot `7`**, highlighted odd) plus the top triangle (slot `5`) and shadow triangle (slot `7`).
   - Note: `transformscene` does **not** apply `death_timer`-driven screen shake; the visual punch comes from the 5-frame all-white `flashlight()`, the pulsing `updateglow` palette modulation, and the extruded/pulsing player prism.
5. **Game Over Audio & Timing (`gamelogic` @ `0x470e96..0x470fb7`)**:
   - `death_timer` increments by `expectedFrameDelta` each frame while `0 < death_timer < 100.0`.
   - At **`death_timer == 10.0f`** (10 frames ≈ **167 ms** @ 60 fps):
     - Plays `musicclass::playef(2)` → **`sounds/gameover.ogg`** (guarded by `[superhex+0xbfb8] == 0`, set to `1` after firing).
     - Reports score via `scoreclass::reportScore(stage, best)` and achievement via `reportAchievement(...)` if `best >= 3600` frames (`60.0s`).
   - Retry input check in `gameinput` (`0x46d258`, `0x46d9c5`): checks `death_timer` and transitions back to stage select or instant restart (`flashlight_timer = 5.0f`, `death_timer = 60.0f` when entering menu/transition in `gameinput` @ `0x46dad9..0x46e102`).
   - `drawgui_shapes` (`0x44b583..0x44b5b4`): displays Game Over overlay once `death_timer > 1.0f` (after `flashlight` clears) and `[game+0xf4] >= 300`.

### SFX Index Map (`musicclass::loadmusic` @ `0x475780`)
| Index | Asset | Index | Asset |
|---:|---|---:|---|
| `0` | `sounds/begin.ogg` | `8` | `sounds/square.ogg` |
| `1` | `sounds/excellent.ogg` | `9` | `sounds/pentagon.ogg` |
| `2` | `sounds/gameover.ogg` | `10` | `sounds/hexagon.ogg` |
| `3` | `sounds/start.ogg` | `11` | `sounds/menuselect.ogg` |
| `4` | `sounds/die.ogg` | `12` | `sounds/menuchoose.ogg` |
| `5` | `sounds/rankup.ogg` | `13` | `sounds/awesome.ogg` |
| `6` | `sounds/line.ogg` | `14` | `sounds/wonderful.ogg` |
| `7` | `sounds/triangle.ogg` | `15` | `sounds/superhexagon.ogg` |

---

## 2. Menu Locked Stage Colors (`setpal(100)` vs `setpal(101)`)

When browsing Stage Select (`gamemode == -1` in `superhex::gameinput`), selecting an **unlocked** stage calls **`setpal(100, ...)`** (`0x64`), while selecting a **locked Hyper stage (3, 4, 5)** sets `[superhex+0x5460] = 2` and calls **`setpal(101, false)`** (`0x65`) at `0x46e569`, `0x46e71d`, `0x46fa14`.

All menu elements read straight from the active palette slots `cur[0..8]` (plus pure black `color_id = -1` and pure white `(255,255,255)` for text):

| Slot | Role on Stage Select / Menu | Unlocked `setpal(100)` (`0x465708`) | Locked Hyper `setpal(101)` (`0x465d40`) |
|---:|---|---|---|
| `0` | Background wedge A (clear color) | `(38, 38, 38)` | `(38, 7, 7)` |
| `1` | Background wedge B | `(48, 48, 48)` | `(48, 9, 9)` |
| `2` | Center hexagon / wall even / borders | `(121, 121, 121)` | `(121, 24, 24)` |
| `3` | Wall odd | `(121, 121, 121)` | `(121, 24, 24)` |
| `4` | Skew button / trapezoid inner fill | `(82, 82, 82)` | `(82, 16, 16)` |
| `5` | Player triangle / accent | `(64, 64, 64)` | `(64, 6, 6)` |
| `6` | Highlighted even / header band / borders | `(121, 121, 121)` | `(121, 24, 24)` |
| `7` | Skew button outer bevel / `LOCKED` text | `(121, 121, 121)` | `(121, 24, 24)` |
| `8` | 5-sided pentagon 3rd wedge | `(121, 121, 121)` | `(121, 24, 24)` |
| `-1` | Arrow button border & arrow triangles | `(0, 0, 0)` | `(0, 0, 0)` |

- **`LOCKED` label (`drawgui_text` @ `0x44f3c8..0x44f3ed`)**: drawn using palette **slot `7`** (`[gfx+0x26ec, +0x2714, +0x273c]` = `(121, 24, 24)` in locked red mode).
- **Unlock hint text**: `"COMPLETE HEXAGON TO UNLOCK"`, `"COMPLETE HEXAGONER TO UNLOCK"`, `"COMPLETE HEXAGONEST TO UNLOCK"`.
- **Title / Menu primary headers**: pure white `(255, 255, 255)` or palette slot `7` depending on panel.

---

## 3. UI Animations (`drawgui_shapes` + `drawgui_text` + helpers)

- **Title Logo & Skew Panels**:
  - Drawn via `drawskewpoly_left`, `drawskewpoly_center`, `drawskewpoly_center_button`, and `drawskewpoly_center_border`, projected with perspective skew (`[game+0x5580]`).
  - `drawskewpoly_center_button` (`0x442a30`): draws an outer bevel quad in **slot `7`** expanded `(-6, -4)` to `(+6, +4)` behind an inner fill quad in **slot `4`**.
  - On Stage Select / Title, horizontal/vertical offsets are driven by `[gfx+0x1214]`, `[gfx+0x2144]`, `[gfx+0x130]`, `[gfx+0x144]`, and button offset `[game+0x5594]` (`0x44b902..0x44b93c`), scaled by `[game+0x5458]` (aspect/scale factor).
- **Left / Right Arrow Buttons (`drawleftbutton` @ `0x442330`, `drawrightbutton` @ `0x4426b0`)**:
  - Outer shadow/border quad: pure black (`color_id = -1`), offset **`(x - 5, y + 8)`**.
  - **Unpressed (`pressed == false`)**: inner face sits at **`(x, y)`** (`+5, -8` relative to border).
  - **Pressed (`pressed == true`, `0x442680`)**: inner face shifts **`(+2, -2)`** toward the shadow with vertical margin adjustment (`y - 3, h + 6`), giving a crisp tactile press-in effect.
  - Inner triangle glyph: pure black (`color_id = -1`), sized proportionally from button bounds (`0.1, 0.15, 0.2, 0.25, 0.3, 0.4`).
- **Menu Box Buttons (`drawbox` in `drawgui_shapes` @ `0x44d9db..0x44dd11`)**:
  - Selected/hovered box expands by **`2 px` on every side** (e.g. `0x26f..0x2af, 0x166..0x183` vs idle `0x271..0x2ad, 0x168..0x181`).
- **Game Over Band (`drawgui_shapes` @ `0x44b583..0x44b5f4`, `0x44ca1a..0x44ca9d`)**:
  - Triggered after the 5-frame all-white `flashlight()` finishes (`death_timer > 1.0f` and `[game+0xf4] >= 300`).
  - Uses `drawskewpoly_left` with `color_id = 0` and level progress bar via `drawlevel` using `death_timer` and `barprogress()`.
  - Screen-wide pulse comes from `helpclass::updateglow` (`2..62` at `2 px/frame`) driving `updatepal(255 - glow)`.
- **Flash on Transitions**: entering Stage Select, starting a stage, or toggling menus triggers a 5-frame white flash (`flashlight_timer = 5.0f`).

---

## 4. Credits List & `REWATCH THE ENDING?`

### Main Credits Pages (`drawgui_text` @ `0x45347e..0x453936`, `0x458415..0x459d58`)
**Page 1** (`PAGE 1/3` or `PAGE 1/4`, also `PAGE 1/2` variant):
- `GAME BY` — `TERRY CAVANAGH` — `WWW.DISTRACTIONWARE.COM`
- `MUSIC BY` — `CHIPZEL` — `CHIPZELMUSIC.BANDCAMP.COM`
- `VOICE BY` — `JENN FRANK` — `WWW.INFINITELIVES.NET`
- `PORT BY` — `ETHAN LEE` — `FLIBITIJIBIBO.COM` *(present in Linux/PC 3/4-page layout)*

**Pages 2–3** (`TESTING AND FEEDBACK BY`): exact ordered list from `gameclass::initcredits()` (`0x443800`, 22 entries):
1. `ADAM SALTSMAN`
2. `ALAN HAZELDEN`
3. `ANDI MCCLURE`
4. `ANDY MOORE`
5. `BENNETT FODDY`
6. `BRANDON BOYER`
7. `BRANDON ROTHWEILER`
8. `BRANDON WILLIAMSON`
9. `CHRISTIAN DE CHENU`
10. `COLIN NORTHWAY`
11. `DAVID DING`
12. `IAN SNYDER`
13. `JASPER BYRNE`
14. `JEREMY PENNER`
15. `JOHN POLSON`
16. `KEVIN MESSMAN`
17. `NAOMI CLARK`
18. `HAYDEN SCOTT-BARON`
19. `NICOLAI TROSHINSKY`
20. `RUARI O'SULLIVAN`
21. `SOPHIE HOULDEN`
22. `STEPHEN LAVELLE`

**Final Page** (`PAGE 4/4`, or `PAGE 3/3` in alternate branch @ `0x45767b`):
- Displays **`"REWATCH THE ENDING?"`** (light gray `(196, 196, 196)` = `0xc4`).
- **Trigger (`superhex::gameinput` @ `0x46ee40..0x46eecd`)**: pressing Action when on credits page index `3` (`[superhex+0x5464] == 3`) sets `[superhex+0x28d0] = 0x33`, `[superhex+0x5474] = 1`, `[superhex+0x28d8] = 40.0f`, calls `restarthyper()`, and invokes `gameclass::secretending(gfx, music)`.
- Also includes `"THANK YOU FOR PLAYING"` (pure white `(255, 255, 255)`) in the ending/completion flow (`0x450f69`).

---

## 5. Leaderboard & High Scores (`scoreclass` + `CSteamLeaderboards` + `gameclass`)

### Online Leaderboards (`scoreclass` @ `0x4794c0..0x47a074`, `CSteamLeaderboards` @ `0x470370..0x4709a0`)
- **Per-stage boards** (`scoreclass::getleaderboardname` @ `0x4796f0`, table at `0x596640`):
  - `0`: `LEADERBOARD_HEXAGON` (default)
  - `1`: `LEADERBOARD_HEXAGONER`
  - `2`: `LEADERBOARD_HEXAGONEST`
  - `3`: `LEADERBOARD_HYPERHEXAGON`
  - `4`: `LEADERBOARD_HYPERHEXAGONER`
  - `5`: `LEADERBOARD_HYPERHEXAGONEST`
- **Two tables in `scoreclass`**:
  - **Global** at `[scoreclass+0x8]`, **500 entries** (`0x1f4`, stride `0x10`: `std::string name`, `int rank`, `int score`).
  - **Friends** at `[scoreclass+0x1f48]`, **500 entries** (`0x1f4`, stride `0x10`).
- **Download range**: `CSteamLeaderboards::DownloadScores()` requests `k_ELbDataRequestGlobalAroundUser` (`1`) with offsets **`-250` (`0xffffff06`) to `+250` (`0xfa`)**, capped at `500` entries in `OnDownloadScore`.
- **Name sanitization (`processleaderboards`)**: uppercased via `ofToUpper`, replaces/filters `[`, `]`, `|`, truncates to **16 characters** (`cmp rbx, 0x10`).
- **Default / placeholder values** (`scoreclass::scoreclass()`):
  - Every entry initializes to `name = "ERROR"`, `rank = 0`, `score = 0`.
  - Default local player name: `"PLAYER"`.
- **UI headers**: `"<STAGE> GLOBAL HIGHSCORES"`, `"<STAGE> TOP 500 - VERSUS FRIENDS"`, `"FETCHING DATA FROM STEAM / PLEASE WAIT"`, `"ERROR: SCORES UNAVAILABLE"`, `"ERROR: STEAM UNAVAILABLE"`, `"ADD FRIENDS ON STEAM TO FILL THIS LEADERBOARD"`.

### Local / Arcade High-Score Table (`gameclass::checkhighscore` @ `0x443110`, `gameclass::gameclass` @ `0x447af0`)
- **Per-stage**: **6 stages** (`base_stage + (hyper ? 3 : 0)`), **5 entries per stage** = **30 entries total**.
  - Names (`std::string[30]`): `[game+0x5620]`
  - Scores (`int[30]`, 60 fps frames): `[game+0x5710]`
- **Default placeholder entries** (initialized identically for all 6 stages @ `0x447af0..0x447bae`):

| Rank | Default Name | Default Score (frames) | Time |
|---:|---|---:|---:|
| 1 | `HEXAGON` | `3600` (`0xe10`) | `60:00` |
| 2 | `PENTAGON` | `2700` (`0xa8c`) | `45:00` |
| 3 | `SQUARE` | `180` (`0xb4`) | `3:00` |
| 4 | `TRIANGLE` | `120` (`0x78`) | `2:00` |
| 5 | `LINE` | `60` (`0x3c`) | `1:00` |

---

## 6. Secret Ending (`secretending` + `compose3dframe_ending` + `draw3dscene_ending`)

### Initialization (`gameclass::secretending` @ `0x440c40`)
- Sets `base_stage = 4`, `gamemode = 4` (ending renderer), `flashlight_timer = 10.0f` (`0x41200000`).
- Calls `restart()`, plays **`music5.dat`** (`musicclass::play(5)`), plays **`sounds/start.ogg`** (`playef(3)`).
- Calls **`setpal(30, false)`** (pure white `(255,255,255)` on pure black `(0,0,0)`).
- Sets `[game+0x53fc] = 1` (ending flag), `[game+0x28dc] = 7` (sides/tunnel count), `[game+0x28e8] = 8` (bouncing rotation), `ending_phase = 0`, `ending_start_ms = ofGetElapsedTimeMillis()`.
- Clears buffers and calls `graphicsclass::fulldetach()`.

### Renderer Geometry (`compose3dframe_ending` @ `0x463520`, `draw3dscene_ending` @ `0x466cf0`)
- Uses `setpoint(..., z = 20000)` to build a deep perspective 3D tunnel of quads (`draw3dquad`, color slots `1`/`2` for the center 4-, 5-, or 6-sided polygon and ring walls, alternating slots `2`/`3` for tunnel wall segments).
- Supports **4-, 5-, and 6-sided** tunnel shapes (`[game+0xfc] == 4, 5, 6`), morphing/drawing the extruded rings and central shape as the ending progresses.
- Uses `superRemainder(..., ...)` at the end of `compose3dframe_ending` for smooth cyclic tunnel wrap/phase stepping.

### Scripted Phase Timeline (`superhex::gamelogic` @ `0x47215a`)
Elapsed time `t = [superhex+0x5620]` is in **milliseconds** since ending start; speed is `[superhex+0x28d8]` (float); rotation mode is `[superhex+0x2900]`; tilt enable is `[superhex+0x5410]`.

| Phase | Trigger | Speed | Rot Mode | Camera / Tilt | Palette Change |
|---:|---|---:|---:|---|---|
| `0` | start | `0` | — | `nullotisrotate()` | `setpal(30)` (W/B) |
| `1` | ramps `+delta` to `5.0` | `0 → 5` | — | `nullotisrotate()` | — |
| `2` | `t > 24,499 ms` (`0x5fb3`) | `20` (`0x41a00000`) | `1` | `nullotisrotate()` → enable tilt | `changepal(9)` |
| `3` | `[+0x5410] == 0` | `20` | `1` | `nullotisrotate()` | — |
| `4` | `t > 35,499 ms` (`0x8aab`) | `35` (`0x420c0000`) | `2` | `nullotisrotate()` → enable tilt | `changepal(10)` |
| `5` | `t > 43,999 / 44,999 / 45,999 ms` (`0xabdf`, `0xafc7`, `0xb3af`); exit `t > 46,499 ms` (`0xb5a3`) | `35` | `3` | cycles pals `12 → 13 → 14` | `changepal(12/13/14)` → `changepal(7)` |
| `6` | `t > 57,599 ms` (`0xe0ff`) | `45` (`0x42340000`) | `4` | `otisrotate()`, `seekangle(20)` | — |
| `7` | `t > 68,599 ms` (`0x10bf7`) | `45` | `3` | `otisrotate()`, `seekangle(20)` | `changepal(5)` |
| `8` | `t > 96,199 ms` (`0x177c7`) | `45` | `5` | `otisrotate()`, `seekangle(20)`, sets `[+0x5414]=1` | `changepal(1)` |
| `9` | `t > 107,499 ms` (`0x1a3eb`) | `45` | `6` | `nullotisrotate()`, `seekangle(30)` | `changepal(3)` |
| `10` | `t > 113,999 ms` (`0x1bd4f`) | `45` | `6` | sets `[+0x170]=1` | — |
| `11` | `t > 117,999 ms` (`0x1ccef`) | `30` (`0x41f00000`) | `5` | `seekangle(30)`, sets `[+0x170]=2` | → Phase `101` |
| `101` | `t > 129,499 ms` (`0x1f9db`) | `30` | `5` | sets `[+0x170]=2` | → Phase `12` |
| `12` | `t > 139,999 ms` (`0x222df`) | `20` (`0x41a00000`) | `2` | `seekangle(30)` | `changepal(200)` |
| `13` | `t > 151,299 ms` (`0x24f03`) | `40` (`0x42200000`) | `8` | `seekangle(0)` | `changepal(30)` (W/B) |
| `14` | `t > 163,499 ms` (`0x27eab`, ~2m43.5s) | `40` | `8` | — | `musicclass::stop()` → Phase `15` |
| `15` | end state | — | — | Holds after `music5.dat` stops | Exits to menu / `"GAME COMPLETE"` / `"THANK YOU FOR PLAYING"` |

*Note*: `musicclass::playef` indices in phase transitions are exact; `changepal(200)` (`0xc8`) triggers the fallback/fade palette transition in `setpal`.
