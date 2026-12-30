# Super Hexagon — Exact Secret Ending, Credits, Stage Select & Death/Game Over Specification

Extracted via direct disassembly of the unstripped Linux x86-64 Steam binary (`~/.local/share/Steam/steamapps/common/Super Hexagon/SuperHexagon`). All coordinates are at the baseline desktop canvas **`768×480`** (`device.platform == 0`, `device.screenmode == 0`, `gfx.sc[i] == i`, `gfx.scy[i] == i`, aspect-adjust offsets `gfx+0x213c..+0x2168 == 0`, verified in `graphicsclass::initgfx()` @ `0x46799b..0x467d11`).

---

## 0. Shared Struct & Field Offset Reference

`superhex` embeds `gameclass` at **`+0x18`**, `graphicsclass` at **`+0xbfc8`**, `musicclass` at **`+0x1e4a8`**, and `deviceclass` at **`+0x3bfa8`**.

| `gameclass` offset | `superhex` offset | Type | Name / Role |
|---|---|---|---|
| `+0xb1` | `+0xc9` | `bool` | Unused mobile lockout flag (initialized `0` @ `0x447bf9`; never set to `1` in desktop binary) |
| `+0xd0` | `+0xe8` | `float` | `flashlight_timer` (screen white flash; `10.0f` on Secret Ending, `5.0f` on Death/Stage Select) |
| `+0xec` | `+0x104` | `float` | `death_timer` (`0.0f` alive; set to `1.0f` on death, increments `+delta/frame` up to `100.0f`) |
| `+0xf4` | `+0x10c` | `int` | `center_r` (`40` gameplay/stage select; expands `40 -> 320` on death) |
| `+0xfc` | `+0x114` | `int` | `sides` (`6`, `5`, `4`, or `3`) |
| `+0x100` | `+0x118` | `int` | `center_border_thickness` (`10`) |
| `+0x104` | `+0x11c` | `float` | `board_rot` (degrees, `[0, 360)`) |
| `+0x150` | `+0x168` | `double` | `side_shrink` (morph animation progress) |
| `+0x158` | `+0x170` | `int` | `morph_state` (`0`=none, `1`=shrink sides, `2`=grow sides) |
| `+0x15c` | `+0x174` | `int` | `side_angle` (`360 / sides`, e.g. `60` for hexagon) |
| `+0x168..+0x2877` | `+0x180..` | `enemy[500]` | Wall pool (`20` bytes each: `+0` lane, `+4` dist, `+8` width, `+12` type, `+16` active) |
| `+0x2878` | `+0x2890` | `int` | `num_walls` |
| `+0x287c` | `+0x2894` | `float` | `score` (60 units = 1.00 second) |
| `+0x28a8` | `+0x28c0` | `double` | `delta` (frame delta; `1.0` at 60fps) |
| `+0x28b4` | `+0x28cc` | `float` | `wave_timer` (counts down by `delta` per frame; spawns wave at `<= 0`) |
| `+0x28b8` | `+0x28d0` | `int` | `wave_count` |
| `+0x28c0` | `+0x28d8` | `float` | `wall_speed` |
| `+0x28c8` | `+0x28e0` | `float` | `death_wall_speed` (`100.0f` -> `7.0f` during gameplay start; `-40.0f` on death flyout) |
| `+0x28d4` | `+0x28ec` | `int` | `player_angle` (degrees) |
| `+0x28d8` | `+0x28f0` | `int` | `player_target_angle` (copied to `player_angle` @ `0x47109c`) |
| `+0x28dc` | `+0x28f4` | `int` | `player_move_speed` (`7` stage 0/1 & ending, `9` stage 2, `4` stage select) |
| `+0x28e0` | `+0x28f8` | `float` | `player_hit_flag` (`>= 1.0f` triggers death; `2.0f` on ESC suicide; `5.0f` on Ending finale) |
| `+0x28e4` | `+0x28fc` | `float` | `player_lean` (`[-10.0f, +10.0f]`; banks triangle `-4*lean` deg and tilts board `-lean` deg) |
| `+0x28e8` | `+0x2900` | `int` | `rot_mode` (`0..7` = `±1..4°/f`, `8` = seek `board_rot -> 30.0f` at `4°/f`, `-1` = locked) |
| `+0x2910` | `+0x2928` | `float` | `beat_pulse` (added to `center_r` in `compose3dframe` & `compose3dframe_ending`) |
| `+0x2920` | `+0x2938` | `int` | `current_rank` (`0`=POINT, `1`=LINE, `2`=TRIANGLE, `3`=SQUARE, `4`=PENTAGON, `5`=HEXAGON) |
| `+0x53dc` | `+0x53f4` | `float` | `rot_y` (3D board pitch angle, degrees) |
| `+0x53e0` | `+0x53f8` | `int` | `zoom_effect_state` (`1`=zoom out `+20*delta` to `400`, `2`=zoom back `-20*delta` to `0`) |
| `+0x53ec` | `+0x5404` | `int` | `tilt_effect_state` (`1/2/3` tilts `rot_x` at `+0x53f4`) |
| `+0x53f8` | `+0x5410` | `int` | `spin_burst_state` (`1`=trigger spin burst; `2..4` CW burst, `5..7` CCW burst) |
| `+0x53fc` | `+0x5414` | `int` | `hyper_bg_swap` (`1`=alternating bg wedge color swap) |
| `+0x540c` | `+0x5424` | `int` | `gamemode` (`-2`=Stage Select, `-1`=Title/Menus, `0/1/2`=Stages, `4`=Secret Ending) |
| `+0x5410` | `+0x5428` | `float` | `otis_rot_x` (driven by `otisrotate()`/`nullotisrotate()`, applied in `transformscene`) |
| `+0x5438` | `+0x5450` | `int` | `won_hyper[2]` (`finishedhyper2`: Hyper Hexagonest 60s clear; unlocks Credits Page 4/4) |
| `+0x5448` | `+0x5460` | `int` | `menu_substate` (`0`=Title, `1`=Credits, `2`=Clear Records, `3`=High Scores, `4`=Options, `5..7`=Leaderboards) |
| `+0x544c` | `+0x5464` | `int` | `stage_cursor` (Stage Select `0..5`) / `credits_page` (Credits `0..2` or `0..3`) |
| `+0x5450` | `+0x5468` | `float` | `stage_switch_timer` (`-10.0f` on Left, `+10.0f` on Right) |
| `+0x5458` | `+0x5470` | `float` | `ui_slide` (`10.0f -> 0.0f` at `-delta/frame`) |
| `+0x5460` | `+0x5478` | `bool` | `is_hyper_mode` (`0`=Normal, `1`=Hyper) |
| `+0x5548` | `+0x5560` | `int` | `device.platform` (`0`=Desktop PC/Mac/Linux, `1`=Mobile) |
| `+0x554c` | `+0x5564` | `int` | `device.screenmode` (`0`=Desktop `768×480`, `10/11/12`=Mobile/iPad) |
| `+0x556c` | `+0x5584` | `int` | `win_flag` (`0`=normal, `1`=Level Complete, `2`=Game Complete, `3`=Secret Ending active) |
| `+0x5574` | `+0x558c` | `float` | `win_lockout_timer` (counts up to `60.0f` = 1.0s before Win Confirm is accepted) |
| `+0x55a0` | `+0x55b8` | `vector<string>` | `credits_testers` (22 tester names populated by `initcredits()`) |
| `+0x5600` | `+0x5618` | `int` | `ending_phase` (`0..15`, plus `101` / `0x65`) |
| `+0x5608` | `+0x5620` | `int64` | `ending_elapsed_ms` (`ofGetElapsedTimeMillis() - ending_start_ms`) |
| `+0x5610` | `+0x5628` | `int64` | `ending_start_ms` |
| `+0x5618` | `+0x5630` | `float` | `ending_phase_wait` (used in Phase 1 to pace `wall_speed` ramp) |
| `superhex+0x41..+0x49` | — | `bool` | Action keys: `+0x41` Up/W, `+0x42` Down/S, `+0x43` Left/A, `+0x44` Right/D, `+0x45` Space/Enter/Confirm, `+0x46` Alt, `+0x47` ESC/B, `+0x48` Tab/Y, `+0x49` Clear/X |
| `superhex+0x50` | — | `bool` | `key_lockout` (zeroes `+0x41..+0x47` in `generickeypoll()` until all are released) |
| `superhex+0xbc` | — | `float` | `menu_input_cooldown` (`8.0f` frames on menu/credits/stage-select directional presses) |
| `superhex+0xbfb8` | — | `bool` | `esc_suicide_flag` (set on in-game ESC; suppresses `gameover.ogg` at `death_timer == 10.0f`) |

---

## 1. Secret Ending (`gamemode == 4`)

### 1.1 Triggers & Initialization (`gameclass::secretending()` @ `0x440c40..0x440d03`)

**Two entry paths:**
1. **Beating Hyper Hexagonest (`60s` clear)**: `winlevel()` sets `win_flag = 3` (`0x446e99`), spawns the solid 6-lane wall (`wave 1000` @ `0x47222a`), and kills the player. During death expansion, as soon as `center_r >= 200` (`0x471c72..0x471c8c` -> `0x47289d..0x4728ae`), `gamelogic` calls `secretending(gfx, music)`.
2. **Credits Page 4/4 ("REWATCH THE ENDING?")**: Pressing Confirm (`+0x45`) on Desktop Credits Page 4 (`gameinput` @ `0x46ee57..0x46eee1`) calls `restart()`, `restarthyper()`, sets `wave_count = 51`, `wall_speed = 40.0f`, calls `secretending(gfx, music)`, and sets **`win_flag = 3`** (`0x46eecd`) and `[sh+0x557c] = 1`.

**Exact state set inside `gameclass::secretending()` (`0x440c40..0x440d03`):**
- `flashlight_timer = 10.0f` (`0x41200000` @ `0x440c50`)
- `gamemode = 4` (`0x440c5a`)
- Calls `gameclass::restart()` (`0x440c64`): clears all 500 walls (`num_walls = 0`), sets `sides = 6`, `side_angle = 60`, `side_shrink = 0.0`, `morph_state = 0`, `death_timer = 0.0f`, `score = 0.0f`, `beat_pulse = 0.0f`, `wave_timer = 0.0f`, `center_border_thickness = 10`.
- **Audio**:
  - `music.play(5)` (`0x440c72`) — plays ending track (`5` = `"Courtesy"` / ending music track)
  - `music.playef(3)` (`0x440c7f`) — plays `start.ogg`
- `hyper_bg_swap = 1` (`0x440c84`)
- `player_move_speed = 7` (`0x440c8e`)
- `[game+0x164] = 0.0f` (`0x440c98`)
- `rot_y = 0.0f` (`0x440ca2`)
- `gfx.setpal(30, false)` (`0x1e` @ `0x440cb2`) — pure black bg `(0,0,0)` + pure white fg `(255,255,255)`
- `ending_phase_wait = 0.0f` (`0x440cb7`)
- `rot_mode = 8` (`0x440cc1`) — seeks `board_rot -> 30.0f` at `4°/frame` (`0x4723c0`)
- `ending_phase = 0` (`0x440ccb`)
- `ending_start_ms = ofGetElapsedTimeMillis()` (`0x440cd5..0x440cdd`)
- Calls `gfx.clearbuffers()` (`0x440ceb`) and `gfx.fulldetach()` (`0x440cf8`)
- Note: Because `death_timer = 0.0f` after `restart()`, `gamelogic` (`0x4719ba..0x4719f9`) immediately shrinks `center_r` by `-20/frame` from `200` (if entered from Hyper Hexagonest death) down to `40` over 8 frames.

### 1.2 Exact Phase & Timestamp Timeline (`gamelogic` when `gamemode == 4`)

Every frame (`0x4714e1..0x471549`):
- **Invincibility (`0x4716b1..0x4716be`)**: While `gamemode == 4 && win_flag == 3`, `player_hit_flag` (`[sh+0x28f8]`) is unconditionally overwritten to `0.0f` BEFORE the collision/death check. The player cannot die from walls OR from pressing ESC.
- **Clock**: `ending_elapsed_ms = now_ms - ending_start_ms` (`[sh+0x3c710] - [sh+0x5628]`).
- **Wait gate**: If `ending_phase_wait > 0.0f`, decrement by `delta` and skip the phase state machine for that frame.
- **Rotation mode speeds (`updatevisualeffects` / `gamelogic`)**:
  - `rot_mode 0`: `-1°/f`, `1`: `+1°/f`, `2`: `-2°/f`, `3`: `+2°/f`, `4`: `-3°/f`, `5`: `+3°/f`, `6`: `-4°/f`, `7`: `+4°/f`, `8`: seek `board_rot -> 30.0f` at `4°/f`.
  - `spin_burst_state = 1`: triggers a smooth spin acceleration burst (CW or CCW up to `±7°/frame`, then decelerates back to `0`).
  - `otisrotate()` (`0x420b90`): oscillates `otis_rot_x` (`[game+0x5410]`); `nullotisrotate()` (`0x420c40`): returns `otis_rot_x -> 0.0f`.
  - `seekangle(target)` (`0x420b60`): steps `rot_y` toward `target` by `±1.0f/frame`.

| Phase | Address | Per-Frame Camera | Trigger (`ending_elapsed_ms` or cond) | Actions Fired on Transition |
|---|---|---|---|---|
| **0** | `0x472620` | `nullotisrotate()` | Immediate | `wall_speed = 0.0f`; `ending_phase = 1` |
| **1** | `0x473b57` | `nullotisrotate()` | Every `5.0f` frames (`ending_phase_wait`) | `wall_speed += delta`; if `<= 5.0f`: `ending_phase_wait = 5.0f`; else clamp `wall_speed = 5.0f`, `ending_phase_wait = 0`, `ending_phase = 2` (~25 frames total ramp `0 -> 5`) |
| **2** | `0x47461e` | `nullotisrotate()` | `t > 24,499 ms` (`0x5fb3`) | `wall_speed = 20.0f`, `rot_mode = 1` (`+1°/f`), `spin_burst_state = 1`, `changepal(9)` (Hyper Hexagonest gray/white), `ending_phase = 3` |
| **3** | `0x4745f9` | `nullotisrotate()` | `spin_burst_state == 0` | `ending_phase = 4` |
| **4** | `0x4745a2` | `nullotisrotate()` | `t > 35,499 ms` (`0x8aab`) | `wall_speed = 35.0f`, `rot_mode = 2` (`-2°/f`), `spin_burst_state = 1`, `changepal(10)` (Hexagonest green), `ending_phase = 5` |
| **5** | `0x47254b`, `0x4747f4..0x47493e` | `nullotisrotate()` | Rainbow strobe every **1,000 ms** (`0x3e8`): `36,999` (`11` blue), `37,999` (`12` red), `38,999` (`13` cyan), `39,999` (`14` magenta), `40,999` (`15` yellow), `41,999` (`10` green), `42,999` (`11` blue), `43,999` (`12` red), `44,999` (`13` cyan), `45,999` (`14` magenta) | Calls `changepal(id)` at each threshold. At **`t > 46,499 ms`** (`0xb5a3`): `wall_speed = 35.0f`, `rot_mode = 3` (`+2°/f`), `spin_burst_state = 1`, `changepal(7)` (inverted orange/black), `ending_phase = 6` |
| **6** | `0x4744e5` | `otisrotate()`, `seekangle(20)` | `t > 57,599 ms` (`0xe0ff`) | `wall_speed = 45.0f`, `rot_mode = 4` (`-3°/f`), `spin_burst_state = 1`, `changepal(6)` (Hyper Hexagoner), `ending_phase = 7` |
| **7** | `0x474481` | `otisrotate()`, `seekangle(20)` | `t > 68,599 ms` (`0x10bf7`) | `wall_speed = 45.0f`, `rot_mode = 3` (`+2°/f`), `spin_burst_state = 1`, `changepal(5)` (Hexagoner orange/black), `ending_phase = 8` |
| **8** | `0x474413` | `otisrotate()`, `seekangle(20)` | `t > 96,199 ms` (`0x177c7`) | `wall_speed = 45.0f`, `hyper_bg_swap = 1`, `rot_mode = 5` (`+3°/f`), `spin_burst_state = 1`, `changepal(1)` (purple→red autopal), `ending_phase = 9` |
| **9** | `0x4743a5` | `nullotisrotate()`, `seekangle(30)` | `t > 107,499 ms` (`0x1a3eb`) | `wall_speed = 45.0f`, `rot_mode = 6` (`-4°/f`), `spin_burst_state = 1`, `changepal(3)` (Hyper Hexagon teal→blue), **`morph_state = 1` (6→5 sides)**, `ending_phase = 10` |
| **10** | `0x474380` | *(continues)* | `t > 113,999 ms` (`0x1bd4f`) | **`morph_state = 1` (5→4 sides)**, `ending_phase = 11` |
| **11** | `0x474303` | `seekangle(30)` | `t > 117,999 ms` (`0x1ccef`) | **`morph_state = 2` (4→5 sides)**, `wall_speed = 30.0f`, `rot_mode = 5` (`+3°/f`), `spin_burst_state = 1`, `tilt_effect_state = 1 + int(ofRandom(2.0f))`, `changepal(0)` (Hexagon red→yellow), `ending_phase = 101` (`0x65`) |
| **101** | `0x4742de` | *(continues)* | `t > 129,499 ms` (`0x1f9db`) | **`morph_state = 2` (5→6 sides)**, `ending_phase = 12` |
| **12** | `0x474282` | `seekangle(30)` | `t > 139,999 ms` (`0x222df`) | `wall_speed = 20.0f`, `rot_mode = 2` (`-2°/f`), `spin_burst_state = 1`, `changepal(200)` (`0xc8` → `setpal` default yellow→red), `ending_phase = 13` |
| **13** | `0x474549` | `seekangle(0)` (flattens 3D tilt!) | `t > 151,299 ms` (`0x24f03`) | `wall_speed = 40.0f`, `rot_mode = 8` (seeks `board_rot -> 30.0f`), `spin_burst_state = 1`, `changepal(30)` (`0x1e`, pure black/white), `ending_phase = 14` |
| **14** | `0x4721e8` | *(flat, `rot_mode = 8`)* | `t > 163,499 ms` (`0x27eab`) | **`music.stop()`** (`0x472204`), `ending_phase = 15` |
| **Finale** | `0x47155b..0x47158f` | *(walls cleared)* | `t > 167,999 ms` (`0x2903f`) | `wave_timer = 30.0f`, **`win_flag = 2`** ("GAME COMPLETE"), **`player_hit_flag = 5.0f`** (`0x40a00000` — triggers crash & `center_r` expansion to `320`!), **`gamemode = 2`**! |

**Post-Ending Transition (`0x47155b` -> `0x46da29..0x46db16`)**:
- Setting `gamemode = 2`, `win_flag = 2`, `player_hit_flag = 5.0f` causes `gamelogic` to trigger the death/win sequence: `playef(4)` (`die.ogg`), `center_r` expands to `320`, `playef(14)` (`wonderful.ogg`) plays at `center_r >= 200`, and `drawgui_text` displays **`CONGRATULATIONS` / `GAME COMPLETE`** (`0x44f0ed`, `0x451f7c`) on the black-and-white (`PAL 30`) screen.
- After `win_lockout_timer >= 60.0f` (1.0s), pressing Confirm (`+0x45`) transitions directly to **Credits (`gamemode = -1, menu_substate = 1, credits_page = 0`)** with **`setpal(100, false)`** (neutral gray) and `playef(5)` (`rankup.ogg`).

### 1.3 Secret Ending Wave Spawning (`0x47154a..0x47158f`, `0x472423..0x472514`, `0x473dd5..0x47427d`)

Whenever `wave_timer <= 0.0f`:

| Elapsed Window (`ending_elapsed_ms`) | Wave ID(s) Generated (`generatewave(id)`) | Visual Pattern |
|---|---|---|
| `0 .. 24,499 ms` | `200` (`0xc8`, @ `0x473fdb`) | Opening black-and-white single-gap / simple waves |
| `24,500 .. 35,499 ms` | `0x473f54`: `40%` (`>60`) split 50/50 between `202` (`0xca`) & `201` (`0xc9`); `60%` (`<=60`) pool `{101, 102, 107, 108, 120, 121, 125, 600}` | Hyper Hexagonest monochrome waves |
| `35,500 .. 46,499 ms` | `0x473e58`: `40%` (`>60`) `202`/`201`; `60%` (`<=60`) `{101, 102, 109/110}` | Hexagonest rapid rainbow strobe waves |
| `46,500 .. 68,599 ms` | `0x473ded`: 6-way random `{101, 102, 107, 108, 109/110, 123}` (`0x65, 0x66, 0x6b, 0x6c, 0x6d/0x6e, 0x7b`) | Inverted/Hyper Hexagoner waves |
| `68,600 .. 96,199 ms` | `0x473fa0`: 6-way random `{101, 107, 108, 111/112, 120, 200}` | Hexagoner waves |
| `96,200 .. 139,999 ms` | `0x472453`: **Polygon-aware!** Effective sides = `sides - (morph_state == 1 ? 1 : 0)`:<br>• **6 sides**: `70%` `202` (`0xca`), `30%` `{105/107/108/120/121}`<br>• **5 sides**: `20%` `500` (`0x1f4`), `80%` `300` (`0x12c`)<br>• **4 sides**: `20%` `501` (`0x1f5`), `80%` `301` (`0x12d`)<br>• **3 sides**: `20%` `502` (`0x1f6`), `80%` `302` (`0x12e`) | Morphing 6→5→4→5→6 waves |
| `140,000 .. 151,299 ms` | `202` (`0xca`, @ `0x473f8e`) | Yellow→Red finale wind-down waves |
| **`151,300 .. 163,499 ms`** | **`1001` (`0x3e9`, @ `0x4740b2` -> `0x425ed0..0x4261d9`)** | **Concentric white hexagonal rings!** Spawns ALL 6 lanes (`0..5`) at `dist = 4000` (`0xfa0`), `width = 200` (`0xc8`), `type = 0`, `active = 1`, setting **`wave_timer = 50.0f`** (`0x42480000`, every `0.833s` = `2000` dist spacing at `wall_speed = 40.0f`) |
| `163,500 .. 167,999 ms` | None — sets `wave_timer = 30.0f` (`0x47250a`) | Lets final concentric rings finish collapsing into the center |
| `> 167,999 ms` | None — triggers `win_flag = 2`, `player_hit_flag = 5.0f`, `gamemode = 2` (`0x47155b`) | White flash (`flashlight_timer = 5.0f`), crash sound, `center_r` expands to `320` |

### 1.4 Exact Rendering Differences (`gamemode == 4`)

Verified in `superhex::gamerender()` (`0x479210..0x479335`), `compose3dframe_ending()` (`0x463520..0x464270`), `transformscene()` (`0x420f70`), and `draw3dscene_ending()` (`0x466cf0`):
1. **No HUD / GUI**: `gamerender()` branches on `gamemode == 4` (`0x479210`, `0x479322`) to call `compose3dframe_ending` → `transformscene` → `draw3dscene_ending`, **completely bypassing `drawgui_shapes` and `drawgui_text`** (no timer, no rank bar, no text).
2. **No Player Triangle**: `draw3dscene_ending()` (`0x466cf0`) draws:
   - Background alternating wedges (4, 5, or 6 sides, palette slot `0` clear + slot `1` alternating wedges, plus slot `8` fifth wedge when `sides == 5`).
   - Center polygon **outline only** (palette `slot 2`, thickness `center_border_thickness = 10`, inner radius `center_r + beat_pulse`; no center fill polygon).
   - Walls: every active wall (`dist < [game+0x53d8]`, `lane < sides`) is drawn with palette slot `(wall_index & 1) + 2` (alternating `slot 2` / `slot 3` — both are pure white in `PAL 30`, and note **no player-lane highlight slots `6`/`7`**!).
   - **Zero player triangle calls** (`draw3dtriangle` is never called).
3. **750 ms Background Wedge Swap (`compose3dframe_ending` @ `0x46354f`, `0x463e14`)**: When `hyper_bg_swap == 1`, adds `+side_angle` to the background wedge base angle whenever `(ending_elapsed_ms / 750) % 2 == 1` (`0x2ee = 750 ms`), creating the hypnotic pulsing wedge flip.
4. **3D Tilt (`transformscene` @ `0x420f70`)**: Applies `otis_rot_x` (`[game+0x5410]`) during `gamemode == 1 || gamemode == 4 || [game+0x55cc] == 1` in addition to `rot_y` (`[game+0x53dc]`).
5. **Secret Ending Palettes (`graphicsclass::setpal` @ `0x464ef0`)**:

| Pal ID | Address | Used At (ms) | Slot 0 (BG A) | Slot 1 (BG B) | Slot 2 (Wall/Border) | Slot 3 (Wall Alt) | Slot 4 (Accent) | Slot 6/7 (FG/UI) |
|---|---|---|---|---|---|---|---|---|
| **30** | `0x4659b0` | `0`, `151,300` | `(0,0,0)` | `(0,0,0)` | `(255,255,255)` | `(255,255,255)` | `(255,255,255)` | `(255,255,255)` |
| **9** | `0x465229` | `24,500` | `(76,76,76)` | `(96,96,96)` | `(242,242,242)` | `(242,242,242)` | `(164,164,164)` | `(242,242,242)` |
| **10** | `0x466030` | `35,500`, `42,000` | `(11,82,0)` | `(17,99,0)` | `(70,249,16)` | `(70,249,16)` | `(31,166,0)` | `(70,249,16)` |
| **11** | `0x4662f0` | `37,000`, `43,000` | `(24,0,82)` | `(34,0,99)` | `(109,16,249)` | `(109,16,249)` | `(59,0,166)` | `(109,16,249)` |
| **12** | `0x4655a8` | `38,000`, `44,000` | `(82,11,0)` | `(99,17,0)` | `(249,70,16)` | `(249,70,16)` | `(166,31,0)` | `(249,70,16)` |
| **13** | `0x466190` | `39,000`, `45,000` | `(0,78,82)` | `(0,89,99)` | `(16,215,249)` | `(16,215,249)` | `(0,148,166)` | `(16,215,249)` |
| **14** | `0x464f3f` | `40,000`, `46,000` | `(82,0,78)` | `(99,0,89)` | `(249,16,215)` | `(249,16,215)` | `(166,0,148)` | `(249,16,215)` |
| **15** | `0x466980` | `41,000` | `(82,76,0)` | `(98,96,0)` | `(242,249,16)` | `(242,249,16)` | `(165,163,0)` | `(242,249,16)` |
| **7** | `0x466450` | `46,500` | `(255,128,0)` | `(191,144,0)` | `(40,20,0)` | `(40,20,0)` | `(40,20,0)` | `(64,32,0)` |
| **6** | `0x465408` | `57,600` | `(0,0,0)` | `(40,20,0)` | `(255,128,0)` | `(255,128,0)` | `(255,128,0)` | `(255,128,0)` |
| **5** | `0x4665f8` | `68,600` | `(0,0,0)` | `(40,20,0)` | `(255,128,0)` | `(255,128,0)` | `(255,128,0)` | `(255,128,0)` |
| **1** *(P1→P2)* | `0x4658a0` | `96,200` | `(68,0,67)`→`(71,9,5)` | `autopal` | `(186,15,181)`→`(201,71,57)` | `autopal` | `autopal` | `s6:(211,18,203)`→`(255,83,94)` |
| **3** *(P1→P2)* | `0x4650d8` | `107,500` | `(0,69,68)`→`(7,5,71)` | `autopal` | `(15,186,186)`→`(67,57,201)` | `autopal` | `autopal` | `s6:(18,209,211)`→`(83,100,255)` |
| **0** *(P1→P2)* | `0x465c28` | `118,000` | `(71,17,5)`→`(61,51,6)` | `autopal` | `(193,17,30)`→`(215,189,17)` | `autopal` | `autopal` | `s6:(255,31,55)`→`(255,255,31)` |
| **200** *(default)* | `0x466758` | `140,000` | `(32,32,0)`→`(32,0,0)` | `(48,48,0)`→`(48,0,0)` | `(255,255,0)`→`(255,0,0)` | `(225,225,0)`→`(225,0,0)` | `(164,164,0)`→`(164,0,0)` | — |

### 1.5 Input Handling During `gamemode == 4` (`gameinput` @ `0x46d26b..0x46d340`, `0x46d4c8..0x46d4e6`)

- **NOT skippable!**
  - Pressing Left/Right (`+0x43`/`+0x44`) still silently updates `player_target_angle` and `player_lean` (`0x46d27a`: `gamemode >= 0`), which slightly tilts `transformscene` via `rotatepointx(-player_lean)` while the player triangle remains invisible.
  - Pressing ESC/B (`+0x47`) enters the gameplay suicide block (`0x46d31b..0x46d335`), setting `player_hit_flag = 2.0f`, `key_lockout = 1`, `esc_suicide_flag = 1`. **However**, on the very next `gamelogic()` tick (`0x4716b1..0x4716be`), `gamemode == 4 && win_flag == 3` unconditionally zeroes `player_hit_flag = 0.0f` before the death check — completely neutralizing ESC!
  - Even if `death_timer > 0`, `0x46d4da` explicitly checks `cmp gamemode, 4` and skips the ESC-to-Stage-Select handler.
  - Confirm (`+0x45`), Up, Down, Tab, and Clear do nothing during `gamemode == 4`.

---

## 2. Credits Screen (`gamemode == -1, menu_substate == 1`)

### 2.1 Page Count & Unlock Condition

- **Unlock flag**: **`won_hyper[2] == 1`** (`[game+0x5438] == 1`, saved as `"VARIABLES:finishedhyper2"` — clearing 60 seconds on Hyper Hexagonest).
- **Desktop Linux/PC (`device.platform == 0`, `device.screenmode == 0`)**:
  - **Locked (`won_hyper[2] != 1`)**: **3 pages** (`credits_page` in `{0, 1, 2}` → `"PAGE 1/3"`, `"PAGE 2/3"`, `"PAGE 3/3"`).
  - **Unlocked (`won_hyper[2] == 1`)**: **4 pages** (`credits_page` in `{0, 1, 2, 3}` → `"PAGE 1/4"`, `"PAGE 2/4"`, `"PAGE 3/4"`, `"PAGE 4/4"`). Page 4/4 is the dedicated **`REWATCH THE ENDING?`** page!
- *(Note: On iPad `screenmode == 11`, testers fit on 1 page so locked = 2 pages `1/2..2/2` and unlocked = 3 pages `1/3..3/3` with Rewatch on page 3; desktop Steam ALWAYS takes the `device.platform == 0` path @ `0x450fca` and `0x46eaaf`.)*
- **Background Palette**: Credits runs on `PAL 100` (`0x465708`: BG A `(38,38,38)`, BG B `(48,48,48)`, FG `(121,121,121)`, Accent `(82,82,82)`).

### 2.2 Shared Chrome on Every Credits Page (`768×480` Desktop)

**Shapes (`drawgui_shapes` @ `0x44c770..0x44c879`):**
- **Left Arrow Button** (`0x44c782`): `drawleftbutton(gfx, x=80, y=330, pressed=left)` (`y = 480 - 150 = 330`).
- **Right Arrow Button** (`0x44c79e`): `drawrightbutton(gfx, x=608, y=330, pressed=right)` (`x = 768 - 80 - 80 = 608`, `y = 330`).
- **Top-Right Button Box** (`0x44c7c0..0x44c824`): `drawskewpoly_center_button` behind `"ESC - RETURN TO MENU"` (`game+0x54a8`), `x1 = 768 - len - 30`, `y1 = 0`, `x2 = 768 + 30`, `y2 = 30`, color `-1` (default button style).
- **Page 4 Desktop Box Note (`0x44c84c..0x44c867`)**: `drawgui_shapes` only draws a skewed button box behind `"TAP TO CONFIRM"` on mobile screenmodes (`10, 11, 12`). On Desktop (`screenmode == 0`), **no button box** is drawn behind `"PRESS SPACE TO CONFIRM"` on Page 4 — only the white text!

**Header & Footer Text (`drawgui_text` @ `0x450ead..0x450fb0`):**
- **Title**: `"CREDITS"` — `bigprint(x=0, y=330, "CREDITS", 255, 255, 255, center=true, scale=2)` (`y = 480 - 150 = 330`, centered horizontally).
- **Top-Right Label**: `"ESC - RETURN TO MENU"` (`game+0x54a8`) — `rprint(x=758, y=1, str, 255, 255, 255)`.
- **Bottom Footer**: `"THANK YOU FOR PLAYING"` — `print(x=0, y=450, str, 255, 255, 255, center=true)` (`y = 480 - 30 = 450`).
- **Page Indicator** (on every page): `"PAGE X/3"` or `"PAGE X/4"` — `print(x=0, y=380, str, 164, 164, 164, center=true)` (`y = 480 - 150 + 50 = 380`, RGB `(164, 164, 164)`).

### 2.3 Exact Per-Page Content (`768×480` Desktop, `drawgui_text`)

#### Page 1 (`credits_page == 0`, `0x453454..0x45397b`)
4 credit entries stacked at base Ys `40, 110, 180, 250` (`[gfx+0x29c]=40`, `+0x3b4=110`, `+0x4cc=180`, `+0x5e4=250`). For each entry at `base_y`:
- Role label (`rprint`, right-aligned to `x=180`, `y = base_y + 18`, RGB `(196, 196, 196)`):
- Name (`bigprint`, left-aligned at `x=220`, `y = base_y`, `scale=2`, RGB `(255, 255, 255)`):
- URL (`print`, left-aligned at `x=250`, `y = base_y + 45`, RGB `(128, 128, 128)`):

| Entry | `base_y` | Role (`x=180` right, `y+18`, `#C4C4C4`) | Name (`x=220`, `y`, `scale=2`, `#FFFFFF`) | URL (`x=250`, `y+45`, `#808080`) |
|---|---|---|---|---|
| 1 | `40` | `GAME BY` | `TERRY CAVANAGH` | `WWW.DISTRACTIONWARE.COM` |
| 2 | `110` | `MUSIC BY` | `CHIPZEL` | `CHIPZELMUSIC.BANDCAMP.COM` |
| 3 | `180` | `VOICE BY` | `JENN FRANK` | `WWW.INFINITELIVES.NET` |
| 4 | `250` | `PORT BY` | `ETHAN LEE` | `FLIBITIJIBIBO.COM` |

- Page indicator (`0x453926`): `"PAGE 1/3"` (locked) or `"PAGE 1/4"` (`0x45778c`, unlocked) at `y=380`, centered, RGB `(164, 164, 164)`.

#### Page 2 (`credits_page == 1`, `0x457dfd..0x457fa5`)
- Heading: `"TESTING AND FEEDBACK BY"` — `print(x=0, y=60, str, 196, 196, 196, center=true)`.
- Two columns, 6 rows (`i = 0..5`), `y = 110 + i * 35` (`[gfx+0x16c]=110`, `[gfx+0x174]=35`), RGB `(255, 255, 255)`:
  - Left column (`rprint` at `x = 384 - 20 - 30 = 334`): `testers[0..5]`
  - Right column (`print` at `x = 384 + 20 - 30 = 374`): `testers[6..11]`
  - Exact names from `gameclass::initcredits()` (`0x443800`):
    - Row 0 (`y=110`): `ADAM SALTSMAN` | `BRANDON ROTHWEILER`
    - Row 1 (`y=145`): `ALAN HAZELDEN` | `BRANDON WILLIAMSON`
    - Row 2 (`y=180`): `ANDI MCCLURE` | `CHRISTIAN DE CHENU`
    - Row 3 (`y=215`): `ANDY MOORE` | `COLIN NORTHWAY`
    - Row 4 (`y=250`): `BENNETT FODDY` | `DAVID DING`
    - Row 5 (`y=285`): `BRANDON BOYER` | `IAN SNYDER`
- Page indicator (`0x457f4f`): `"PAGE 2/3"` (locked) or `"PAGE 2/4"` (`0x459670`, unlocked) at `y=380`, centered, RGB `(164, 164, 164)`.

#### Page 3 (`credits_page == 2`, `0x458208..0x4583c5`)
- Heading: `"TESTING AND FEEDBACK BY"` — `print(x=0, y=60, str, 196, 196, 196, center=true)`.
- Two columns, 5 rows (`i = 0..4`), vertically centered via `y = 110 + (35 / 2) + i * 35 = 127 + i * 35` (`0x4582a0..0x4582c0`: `y = 127, 162, 197, 232, 267`), RGB `(255, 255, 255)`:
  - Left column (`rprint` at `x = 334`): `testers[12..16]`
  - Right column (`print` at `x = 374`): `testers[17..21]`
  - Exact names from `initcredits()`:
    - Row 0: `JASPER BYRNE` | `HAYDEN SCOTT-BARON`
    - Row 1: `JEREMY PENNER` | `NICOLAI TROSHINSKY`
    - Row 2: `JOHN POLSON` | `RUARI O'SULLIVAN`
    - Row 3: `KEVIN MESSMAN` | `SOPHIE HOULDEN`
    - Row 4: `NAOMI CLARK` | `STEPHEN LAVELLE`
- Page indicator (`0x45836c`): `"PAGE 3/3"` (locked) or `"PAGE 3/4"` (`0x4596b6`, unlocked) at `y=380`, centered, RGB `(164, 164, 164)`.

#### Page 4 (`credits_page == 3`, Unlocked Only, `0x45498f..0x454a9b`)
- Prompt: `"REWATCH THE ENDING?"` — `print(x=0, y=160, str, 196, 196, 196, center=true)` (`y = 75 + 50 + 25 + 10 = 160`, RGB `(196, 196, 196)`).
- Action Text: `"PRESS SPACE TO CONFIRM"` (`game+0x5520`) — `print(x=0, y=220, str, 255, 255, 255, center=true)` (`y = 200 + 20 = 220`, RGB `(255, 255, 255)`).
- Page indicator: `"PAGE 4/4"` — `print(x=0, y=380, str, 164, 164, 164, center=true)`.

### 2.4 Credits Input Handling (`gameinput` @ `0x46e4e0..0x46e585`, `0x46ed8f..0x46eee1`, `0x46f050..0x46f080`)

- **Repeat Gate**: `menu_input_cooldown` (`[sh+0xbc]`) counts down by `-delta/frame`; directional and confirm actions only run when `menu_input_cooldown <= 0.0f` (`0x46e4e8`).
- **Left (`+0x43`)** (`0x46ed8f..0x46eddc`):
  - If `won_hyper[2] == 1`: `credits_page = (credits_page + 3) % 4` (`0x46fa6b`).
  - Else: `credits_page = (credits_page + 2) % 3` (`0x46eda8`).
  - Sets `menu_input_cooldown = 8.0f` (`0x41000000`), plays **`playef(12)`** (`menuchoose.ogg`).
- **Right (`+0x44`)** (`0x46ede1..0x46ee2e`):
  - If `won_hyper[2] == 1`: `credits_page = (credits_page + 1) % 4` (`0x46f9a8`).
  - Else: `credits_page = (credits_page + 1) % 3` (`0x46edfa`).
  - Sets `menu_input_cooldown = 8.0f`, plays **`playef(12)`** (`menuchoose.ogg`).
- **Confirm (`+0x45`, Space/Enter/A)** (`0x46ee33..0x46eee1`):
  - Active ONLY when `won_hyper[2] == 1 && credits_page == 3`.
  - Calls `restart()`, `restarthyper()`, `secretending(gfx, music)`, sets `win_flag = 3`.
- **ESC / B (`+0x47`, guarded by `key_lockout == 0`)** (`0x46e511..0x46e51b` -> `0x46f050..0x46f080`):
  - **Exits Credits** back to Title Screen!
  - Plays **`playef(5)`** (`rankup.ogg`), sets `menu_substate = 0` (Title), `title_cursor = 2` (`CREDITS`), sets `key_lockout = 1` (`[sh+0x50] = 1`).
- **Clear Records (`'C'`/`'c'` key or `+0x49`)** (`0x46e521..0x46e57d`):
  - Plays **`playef(11)`** (`menuselect.ogg`), switches to `menu_substate = 2` (Clear Records confirmation), calls `setpal(101, false)` (red warning palette), sets `key_lockout = 1`.
- **Mouse Click on Page 1 URLs (`generickeypoll` @ `0x46c634..0x46ce7a`)**: Clicking rows 1/2/3 calls `gotourl()` for `distractionware.com`, `chipzelmusic.bandcamp.com`, or `infinitelives.net`.

---

## 3. Stage Select (`gamemode == -2`) Background & Switching Motion

### 3.1 Entry State (`stageselect()` @ `0x441590`, `gameinput` @ `0x46e3d0..0x46e481`, `0x46e92c..0x46e964`)

- `stageselect()` sets `gamemode = -2`, calls `restart()` (so `sides = 6`, `side_angle = 60`, `death_timer = 0.0f`, walls cleared), sets `stage_switch_timer = 0.0f`, `rank_milestone = -1`, `menu_substate = 1`.
- Entering from **Title** (`0x46e92c`): `stage_cursor = 0` (Hexagon), `playef(11)` (`menuselect.ogg`), `center_r` is already `40`.
- Entering from **Game Over** (`0x46e3d8`): `playef(5)` (`rankup.ogg`), computes `stage_cursor = (6 - (gamemode + (is_hyper ? 3 : 0))) % 6`, sets `flashlight_timer = 5.0f`, `sides = 6`, `player_target_angle = stage_cursor * 60 + 30`, `key_lockout = 1`. `center_r` starts at `320` and shrinks by `-20/frame` down to `40` over 14 frames (`0x4719ba..0x4719f9`).

**Cursor-to-Stage Mapping (`stage_cursor` `0..5`):**
- `0` = Hexagon (PAL `0`)
- `5` = Hexagoner (PAL `5`)
- `4` = Hexagonest (PAL `10`)
- `3` = Hyper Hexagon (PAL `3` if unlocked, `100` if locked)
- `2` = Hyper Hexagoner (PAL `6` if unlocked, `100` if locked)
- `1` = Hyper Hexagonest (PAL `9` if unlocked, `100` if locked)

### 3.2 Exact Stage-Switch Motion (`gameinput` @ `0x46d858..0x46d94a`, `0x46e220..0x46e372`, `0x46e490..0x46e4d5`)

| State | Trigger / Condition | Exact Per-Frame Updates |
|---|---|---|
| **Start Left (`+0x43`)** | `menu_input_cooldown <= 0` & `stage_switch_timer == 0` | `stage_switch_timer = -10.0f`, `menu_input_cooldown = 8.0f`, `playef(12)` (`menuchoose.ogg`) |
| **Start Right (`+0x44`)** | `menu_input_cooldown <= 0` & `stage_switch_timer == 0` | `stage_switch_timer = +10.0f`, `menu_input_cooldown = 8.0f`, `playef(12)` (`menuchoose.ogg`) |
| **During Right Switch** | `stage_switch_timer > 0.0f` (`0x46d8a7..0x46d930`) | `stage_switch_timer -= delta` (**10 frames** @ 60fps)<br>`player_target_angle = int(player_angle - 6.0 * delta)` (**linear `-6°/frame`**, total **`-60°`**)<br>`player_lean = min(+10.0f, player_lean + delta)` (**`+1°/frame`** up to **`+10°`**)<br>On `stage_switch_timer <= 0` (`0x46e490`): `stage_switch_timer = 0.0f`, `stage_cursor = (stage_cursor + 5) % 6`, **snap `player_target_angle = stage_cursor * 60 + 30`** |
| **During Left Switch** | `stage_switch_timer < 0.0f` (`0x46e280..0x46e329`) | `stage_switch_timer += delta` (**10 frames** @ 60fps)<br>`player_target_angle = int(player_angle + 6.0 * delta)` (**linear `+6°/frame`**, total **`+60°`**)<br>`player_lean = max(-10.0f, player_lean - delta)` (**`-1°/frame`** down to **`-10°`**)<br>On `stage_switch_timer >= 0` (`0x46e2c5`): `stage_switch_timer = 0.0f`, `stage_cursor = (stage_cursor + 1) % 6`, **snap `player_target_angle = stage_cursor * 60 + 30`** |
| **Idle** | `stage_switch_timer == 0.0f` (`0x46e330..0x46e372`) | `player_lean` decays linearly toward `0.0f` at `±delta/frame` (10 frames back to `0°`)<br>`player_angle` stays fixed at `stage_cursor * 60 + 30` |

### 3.3 Per-Frame Background, Camera & Player Rendering on Stage Select (`gamelogic` @ `0x472349..0x4723ac`, `0x471695..0x4716ac`, `compose3dframe`, `draw3dscene`, `transformscene`)

- **Do background wedges continuously rotate while idle? NO!**
  - Every single frame in `gamelogic` (`0x472349..0x47236f`), `gamemode == -2` executes:
    ```c
    board_rot = (540 - player_angle) % 360;   // 0x21c = 540
    rot_mode = -1;
    player_move_speed = 4;
    seekangle(45);
    seekangle(45);                            // called TWICE -> rot_y converges to 45° at 2°/frame!
    ```
  - Because `board_rot` is strictly locked to `(540 - player_angle) % 360`, **the background wedges and center hexagon are completely stationary while idle** (locked at `board_rot ∈ {30, 90, 150, 210, 270, 330}°`, flat top/bottom edges).
  - During a Left/Right stage switch, `board_rot` spins **linearly by `±60°` over 10 frames (`±6°/frame`) with NO easing curve** on the spin itself.
- **3D Tilt (`rot_y` & `player_lean`)**:
  - `rot_y` converges to **`45.0f` degrees** at `2°/frame` (`seekangle(45)` × 2).
  - `player_lean` ramps linearly `0 -> ±10°` over the 10-frame switch, then decays `±10° -> 0°` over the next 10 frames:
    - Applied to the entire 3D board in `transformscene()` (`0x421096`) via **`rotatepointx(i, -player_lean)`** (`±10°` roll/tilt).
    - Applied to the player triangle's own heading in `compose3dframe()` (`0x462132..0x462171`) via **`-4.0f * player_lean`** (`±40°` bank).
- **Center Hexagon Radius & Zoom (`center_r` + `beat_pulse`)**:
  - `center_r` clamps to **`40`** (`0x4719db`, shrinking `-20/frame` if returning from Game Over `320`).
  - `beat_pulse` target is pinned to **`60.0f`** (`0x471695..0x4716ac`: sets target `60.0f`, drops by `-delta` to `59.0f` on alternate ticks and snaps back to `60.0f`).
  - Therefore, effective center inner radius in `compose3dframe()` is **`center_r + beat_pulse = 100`** (outer border `110`), and the **player triangle IS rendered** at radius `100 + 14 = 114` (`0x4620f6..0x462122`), pinned at angle `(player_angle + board_rot) % 360 == 180°` (always pointing straight down/bottom on screen).
  - **Special Stage Select triangle color (`draw3dscene` @ `0x467369..0x4673ba`, `0x46746c..0x46748b`)**: Outer triangle uses palette **`slot 4`** when `stage_cursor == 1` (Hyper Hexagonest) or `4` (Hexagonest), else **`slot 5`**; inner triangle always uses **`slot 7`**.
- **UI Slide (`ui_slide`)**: Decays `-delta/frame` (`0x470e68`), not triggered by Left/Right switches (Stage Select text snaps when `stage_cursor` updates at the end of the 10-frame spin).

---

## 4. Death Sequence, Game Over UI, Input & Retry Audio

### 4.1 Exact Frame-by-Frame Death Timeline (`gamelogic` during `death_timer > 0`)

When `player_hit_flag >= 1.0f` (`0x4715a5..0x47160d`, `0x47209a..0x4720aa`):

| Frame / Condition | Binary Address | Exact State & Visual / Audio Events |
|---|---|---|
| **Death Frame 0 (Impact)** | `0x4715a5..0x47160d`, `0x47209a` | • If `!tutorial`: **`music.fadeout()`** (linear 46-frame fadeout @ `0x477570`)<br>• **`playef(4)`** (`die.ogg`)<br>• `death_timer = 1.0f` (`0x3f800000`)<br>• `death_wall_speed = 0.0f` (walls **freeze completely**!)<br>• `flashlight_timer = 5.0f` (`0x40a00000` — brief white flash)<br>• `player_hit_flag` / hit flag cleared (`[sh+0x2946] = 0`)<br>• `compose3dframe()` (`0x4623e4..0x462970`) switches to rendering **3 expanding player explosion shards** (`draw3dscene` @ `0x4673bf..0x467467`, slot `7` quads) expanding outward as `death_timer` grows |
| **Frames 1 .. 59 (`death_timer` `1 -> 60`)** | `0x470ea1..0x470ed4` | • `death_timer += delta` (clamps at `100.0f`)<br>• **Pause phase**: `center_r` stays **`40`**, walls stay **frozen** (`death_wall_speed = 0.0f`), `ui_slide` pinned to `10.0f` (`0x471dac`) |
| **Frame 10 (`death_timer == 10.0f`)** | `0x470ed5..0x470f23` -> `0x4728be` | • Exact float equality check `ucomiss xmm2, 10.0f`!<br>• Plays **`playef(2)` (`gameover.ogg`)** UNLESS: tutorial (`[sh+0x5575] != 0`), `win_flag != 0`, arcade high-score entry (`[sh+0x57d0] != 0`), OR **`esc_suicide_flag == 1`** (`[sh+0xbfb8] == 1`, which it clears back to `0` at `0x470f1d`!) |
| **Frame 40+ (`death_timer >= 40.0f`)** | `0x4717a9..0x4717b5` -> `0x472519` | • Calls **`seekangle(0)`** every frame — flattens 3D board tilt `rot_y -> 0°` at `1°/frame`! |
| **Frame 60 .. 74 (`death_timer >= 60.0f`)** | `0x471c65..0x471d94` | • **`center_r` expansion**: `center_r += 20` per frame (`40 -> 60 -> 80 -> ... -> 320` in **14 frames**, reaching `300` on frame 73 and `320` on frame 74!)<br>• **Wall flyout**: sets **`death_wall_speed = -40.0f`** (`0xc2200000` @ `0x471c68`) — all remaining walls fly rapidly outward off-screen!<br>• **At `center_r >= 200` (Frame 68)** (`0x471c72..0x471cca`):<br>&nbsp;&nbsp;- If `win_flag == 3`: calls **`secretending()`** (`0x47289d`)!<br>&nbsp;&nbsp;- Else if `win_flag > 0` (or arcade high score) and not already attached: plays **`playef(14)` (`wonderful.ogg`)** once (`0x471cbe`)!<br>&nbsp;&nbsp;- Calls `gfx.attach()` (`0x471cca`). |
| **Frame 73 (`center_r == 300 > 299`)** | `0x471d94..0x471db6`, `0x44b5aa`, `0x44f07f` | • `gamelogic` stops resetting `ui_slide = 10.0f` (was pinned while `center_r <= 299` / `0x12b`)<br>• `drawgui_shapes` (`0x44b5aa`) and `drawgui_text` (`0x44f07f`) **begin rendering Game Over UI** (`center_r > 299`)!<br>• **`ui_slide` animates `10.0f -> 0.0f`** at `-delta/frame` (`0x470e68..0x470e92`) over **10 frames (`0.167s`, Frames 73..83)**! |
| **Frame 74 (`center_r == 320`)** | `0x471ccf..0x471d14` | • When `center_r > 320`, clamps **`center_r = 320`** (`0x140`), sets `rot_mode = 1` (`+1°/f` slow idle rotation), and calls **`music.stop()`** (`0x471d0f`)<br>• **Retry (`Space`/`Enter`/`Up`/`A`) and High Scores (`Tab`/`Y`) unlock**! |

### 4.2 Game Over UI Layout & `drawlevel()` Specification (`768×480` Desktop)

`drawgui_shapes` (`0x44b5aa`) and `drawgui_text` (`0x44f07f`) draw the Game Over HUD once `death_timer >= 1.0f && center_r > 299`.

**Note on `ui_slide` (`[game+0x5458]`, `10.0f -> 0.0f`):**
- **Left panel** slides in from left by **`-60 * ui_slide`** (`[gfx+0x2ec] = 60`, `[gfx+0x128c] = 60` -> starts `600px` off-left).
- **Right panel** slides in from right by **`+60 * ui_slide`** (starts `600px` off-right).
- **Top bar** (`TAB - HIGH SCORES`, `ESC - STAGE SELECT`, Stage title) slides in from top by **`-15 * ui_slide`** (`-150px` off-top).
- **Bottom bar** (`PRESS SPACE TO RETRY`) slides in from bottom by **`+15 * ui_slide`** (`+150px` off-bottom).

**Game Over UI Elements (`win_flag == 0`):**
1. **Top-Left**: `"TAB - HIGH SCORES"` (`game+0x5500`) inside skewed button (`drawgui_shapes` @ `0x44cc40`, `drawgui_text` @ `0x44f52b`: `x=11`, `y = 1 - 15*ui_slide`).
2. **Top-Right**: `"ESC - STAGE SELECT"` (`game+0x54b8`) inside skewed button (`x = 768 - len - 30`, `y = 1 - 15*ui_slide`).
3. **Top-Center**: Stage name (`HEXAGON` / `HEXAGONER` / `HEXAGONEST`, plus `HYPER MODE` sub-bar if hyper) on skewed top banner (`0x44bc4d..0x44bd17`).
4. **Right Side (`LAST` & `BEST` / `NEW HIGH SCORE`)** (`0x44bae8..0x44bc30`, `0x44c3a0..0x44c4e0`, `0x44f63a..0x44f8e0`):
   - Upper right skewed bar (`y = 162 - 5 .. 162 + 30`, sliding `+60*ui_slide`): `"LAST"` (`x = 768 - 332 + 60*ui_slide`, `y = 162`) + `<sec>:<cs>` (`rbigprint` at `x = 768 - 89 + 60*ui_slide`, `y = 159`, `:cs` `print` at `x = 768 - 85 + 60*ui_slide`, `y = 177`).
   - Lower right skewed bar (`y = 252 - 5 .. 252 + 30`, sliding `+60*ui_slide`): either `"NEW HIGH SCORE"` (`x = 768 - 280 + 60*ui_slide`, `y = 252`) when new record, OR `"BEST"` (`x = 768 - 300 + 60*ui_slide`, `y = 252`) + `<best_sec>:<best_cs>`.
5. **Left Side (`LEVEL X`, Rank Name, `drawlevel()` Polygon Icon, `NEXT LEVEL AT` / `STAGE COMPLETE`)** (`0x44be60..0x44bfdf`, `0x44ca00..0x44caa2`, `0x44cd28..0x44cd5e`, `0x44f907..0x44fb60`):
   - **`LEVEL <rank+1>`** (`bigprint`, `y = 162`, sliding `-60*ui_slide`) and **Rank Name** (`POINT`, `LINE`, `TRIANGLE`, `SQUARE`, `PENTAGON`, `HEXAGON` at `y = 162 + 45 = 207`).
   - **What is drawn next to `LEVEL X`? `gameclass::drawlevel()` IS drawn directly to the right of `LEVEL X`!**
     - Verified at `drawgui_shapes` **`0x44ca00..0x44ca9d`** (`current_rank <= 5`) and **`0x44cd28..0x44cd59`** (`current_rank > 5`, clamped to `rank = 5`):
       ```c
       cx = [game+0x124] + [game+0x128] + 73 - 60.0f * ui_slide;
       cy = 195;                       // [gfx+0xf0] = 195
       rank = min(current_rank, 5);    // [game+0x2920]
       angle = (int)board_rot;         // rotates live with board_rot!
       radius = 25;                    // [gfx+0xf4] = 25
       drawlevel(gfx, cx, cy, rank, angle, radius);
       ```
     - *(The ONLY other callsite of `drawlevel()` in the entire binary is at `0x44d6de` on the Steam Leaderboards screen `menu_substate == 5`, where it draws a spinning hexagon `rank=5, angle=(2*board_rot)%360, radius=15` at `(595, 264)` as a loading spinner while `[game+0x9678] != 0`.)*
   - **Below `LEVEL X`**: If `rank < 5`, `"NEXT LEVEL AT"` (`x = 140 - 60*ui_slide`, `y = 242`) + next threshold time (`x = 200 - 60*ui_slide`, `y = 267`); if `rank >= 5`, `"STAGE COMPLETE"`.
6. **Bottom Center**: `"PRESS SPACE TO RETRY"` (`game+0x54d8`, `0x44caaf..0x44cb55`, `0x451830..0x4518e6`) inside centered skewed bar (`y = 445 + 15*ui_slide .. 480 + 15*ui_slide`).

**Exact `gameclass::drawlevel(gfx, cx, cy, rank, angle, radius)` Geometry (`0x420180..0x420665`):**
Computes `sides = rank + 1`, drawn in **palette `slot 7`** (with border thickness `[gfx+0x124] = 5px`):
- `rank == 0` (`sides == 1`, **POINT**): Small rotated square/diamond of radius `r = radius / 4` (`6px`), 4 vertices at `angle + 0°, 90°, 180°, 270°`, filled via `drawgui3dquad` in `slot 7`.
- `rank == 1` (`sides == 2`, **LINE**): Rotating line segment across diameter (`angle` to `angle + 180°`, rendered with 2 `drawrealline` passes offset by `+5°` for thickness) in `slot 7`.
- `rank >= 2` (`sides == 3, 4, 5, 6`, **TRIANGLE / SQUARE / PENTAGON / HEXAGON**): Rotating hollow regular `sides`-gon outline — `sides` quads via `drawrealline` connecting inner ring (`r = radius = 25`) to outer ring (`r_out = radius + 5 = 30`) at vertex angles `(angle + i * (360 / sides)) % 360`, in `slot 7`.

**Win Screens (`win_flag == 1` or `2`, `0x44f0ed..0x44f176`, `0x451a80..0x451fc8`):**
- Displays `"CONGRATULATIONS"` (`bigprint`, `y=180`, centered, `scale=2`), followed by:
  - `win_flag == 1`: `"LEVEL COMPLETE"` (`y=225`), `"<N>/6 SIDES COMPLETE"`, and `"A NEW HYPER MODE IS AVAILABLE"` (if applicable).
  - `win_flag == 2` (after Secret Ending): `"GAME COMPLETE"` (`bigprint`, `y=250`, centered, `scale=2`).
- Bottom prompt (`game+0x54d0`, `"PRESS SPACE TO CONTINUE"`, `y=320`) appears ONLY once **`win_lockout_timer >= 60.0f`** (`0x44f169`).

### 4.3 Exact Game Over Input Handling & Held-Key Lockout (`gameinput` @ `0x46d4c8..0x46d6d5`, `0x46d9f0..0x46db16`, `generickeypoll` @ `0x46bebd..0x46bf74`)

| Input / State | Unlock Condition | Behavior |
|---|---|---|
| **ESC / B (`+0x47`)** during `death_timer > 0` (`win_flag == 0`, `gamemode != 4`) | **ACTIVE IMMEDIATELY at ANY `death_timer > 0`** (does **NOT** wait for `center_r == 320`!) — guarded only by `key_lockout == 0` (`0x46d4c8..0x46d4e6`) | Jumps to `0x46e3d0`: plays **`playef(5)`** (`rankup.ogg`), calls `stageselect()`, sets `flashlight_timer = 5.0f`, `sides = 6`, `player_target_angle = stage_cursor * 60 + 30`, sets **`key_lockout = 1`** (`[sh+0x50] = 1`). |
| **Retry (`+0x45` Space/Enter/A OR `+0x41` Up/W!)** (`win_flag == 0`) | **`center_r == 320`** (`0x140`, Frame 74 = `1.23s` after impact) AND `[sh+0xc9] == 0` (`0x46d510..0x46d535`, `0x46d780..0x46d79b`) | Restarts current stage immediately (`0x46d615` / `0x46e588` / `0x46ec01`). Note: **Up/W (`+0x41`) ALSO retries** on Desktop! |
| **High Scores (`+0x48` Tab/Y)** (`win_flag == 0`) | **`center_r == 320`** (`0x46d4f0..0x46d50a`) | Plays `playef(5)`, opens Steam Leaderboards (`menu_substate = 5`), sets `key_lockout = 1`. |
| **Left / Right (`+0x43` / `+0x44`)** | — | **DO NOTHING** during `death_timer > 0` (except during arcade high-score name entry `[sh+0x57d0] != 0`). |
| **Win Continue (`+0x45` Space/Enter/A)** (`win_flag == 1` or `2`) | **`center_r == 320`** AND **`win_lockout_timer >= 60.0f`** (`1.0s` after reaching `center_r == 320`! @ `0x46d9f0..0x46da28`) | `win_flag == 1`: `playef(5)`, Stage Select at `lastunlocked()`, `key_lockout = 1`.<br>`win_flag == 2`: `playef(5)` × 2, Credits (`menu_substate = 1`), `setpal(100)`, `key_lockout = 1`. |

**How Held Keys Are Prevented from Triggering Accidental Retry or Exit:**
1. **`key_lockout` (`[superhex+0x50]`, `generickeypoll` @ `0x46bebd..0x46bf74`)**: Whenever `key_lockout == 1`, `generickeypoll()` checks all 7 action keys (`+0x41..+0x47`). If **any** is held, it zeroes ALL 7 keys (`0x46bf58..0x46bf74`). Only when **all 7 are released simultaneously** does it clear `key_lockout = 0` (`0x46bef9`).
2. **In-game ESC suicide (`0x46d31b..0x46d335`)**: Sets `key_lockout = 1` AND `esc_suicide_flag = 1`. Therefore, holding ESC to abort a run will **not** immediately bounce through Game Over to Stage Select — you must release ESC first. Pressing ESC on Game Over sets `key_lockout = 1` again (`0x46e474`) so you don't also bounce through Stage Select to Title.
3. **Normal Wall Death (`0x4715a5`)**: Does **NOT** set `key_lockout = 1`. Instead:
   - Retry (`Space`/`Enter`/`Up`/`A`) is gated behind `center_r == 320` (**74 frames / 1.23s** after collision), while Left/Right (the keys actually held during play) are ignored on Game Over.
   - Win Continue (`win_flag == 1/2`) adds an extra **60-frame (`1.0s`) `win_lockout_timer`** gate after `center_r == 320`.

### 4.4 Exact Death & Retry Audio Calls

| Event | Exact Binary Address | Exact Audio Calls |
|---|---|---|
| **Death Impact (Frame 0)** | `0x4720aa`, `0x4715c7` | `music.fadeout()` *(linear 46-frame fade; skipped in tutorial)* + **`playef(4)` (`die.ogg`)** |
| **Death Frame 10 (`death_timer == 10.0f`)** | `0x470ed5..0x470f1c` -> `0x4728ca` | **`playef(2)` (`gameover.ogg`)** *(skipped if tutorial, `win_flag > 0`, arcade high-score, OR ESC suicide `[sh+0xbfb8] == 1`)* |
| **Win / High-Score (`center_r >= 200`, Frame 68)** | `0x471c72..0x471cbe` | **`playef(14)` (`wonderful.ogg`)** *(once; skipped if `win_flag == 3` which launches `secretending()` instead)* |
| **Expansion Complete (`center_r > 320`, Frame 74)** | `0x471cd5..0x471d0f` | **`music.stop()`** |
| **Game Over -> Retry (`Space`/`Enter`/`Up`/`A`)** | `0x46d615..0x46d643` (Stage 0)<br>`0x46ec01..0x46ec2f` (Stage 1)<br>`0x46e588..0x46e5b6` (Stage 2) | `restart()` → **`music.play(stage_id + 1)`** (`1`, `2`, or `3` — restarts stage track from random offset!) + **`playef(0)` (`begin.ogg`)** + **`playef(3)` (`start.ogg`)**<br>*(**NO** `menuselect` / `menuchoose` SFX plays on Retry!)* |
| **Game Over -> Stage Select (`ESC`/`B`)** | `0x46e3d8..0x46e3e4` | **`playef(5)` (`rankup.ogg`)** |
