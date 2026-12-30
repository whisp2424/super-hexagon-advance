# Super Hexagon — Exact Morph, Collision & In-Game HUD Specification

Verified directly from the unstripped Linux x86-64 Steam binary (`~/.local/share/Steam/steamapps/common/Super Hexagon/SuperHexagon`). All addresses, struct offsets, formulas, wave definitions, and pixel coordinates (baseline `768×480`, 60 fps delta = `1.0`) come straight from disassembly.

---

## Quick Struct Offset Reference

`superhex` embeds `gameclass` at `+0x18`, `graphicsclass` at `+0xbfc8`, `musicclass` at `+0x1e4a8`, `helpclass` at `+0x3bf30`.

| `gameclass` | `superhex` | Type | Field |
|---:|---:|---|---|
| `+0xf4` | `+0x10c` | `int` | `center_r` (`40` gameplay, `320` death/menus) |
| `+0xfc` | `+0x114` | `int` | `sides` (`6`, `5`, `4`) |
| `+0x104` | `+0x11c` | `float` | `board_rot` (degrees, `[0, 360)`) |
| `+0x124` | `+0x13c` | `int` | scratch (`cur_sector` in `gamelogic` / `player_sector` in `compose3dframe`) |
| `+0x150` | `+0x168` | `double` | `side_shrink` (`0.0..1.0` during morph) |
| `+0x158` | `+0x170` | `int` | `morph_state` (`0` idle, `1` shrink, `2` grow-init, `3` grow, `4` gameover-grow-init, `5` gameover-grow) |
| `+0x15c` | `+0x174` | `int` | `side_angle = int(360.0 / (sides - side_shrink))` |
| `+0x164` | `+0x17c` | `float` | `side_morph_timer` (Stage 0 morph wave cadence counter) |
| `+0x168 + i*0x14` | `+0x180 + i*0x14` | `struct[500]` | `enemy[i]`: `+0x00 int side`, `+0x04 int dist`, `+0x08 int width`, `+0x0c int f4`, `+0x10 bool active` |
| `+0x2878` | `+0x2890` | `int` | `num_enemies` (high-water slot count) |
| `+0x287c` | `+0x2894` | `float` | `score` (60 fps frames) |
| `+0x28a8` | `+0x28c0` | `double` | `delta` (`1.0` at 60 fps) |
| `+0x28b4` | `+0x28cc` | `float` | `wave_timer` |
| `+0x28b8` | `+0x28d0` | `int` | `wave_index` |
| `+0x28c0` | `+0x28d8` | `float` | `wall_speed` (`22.0..40.0`) |
| `+0x28d4` | `+0x28ec` | `int` | `player_angle` (committed board-relative degrees, `[0, 359]`) |
| `+0x28d8` | `+0x28f0` | `int` | `player_next_angle` (candidate angle from `gameinput()`, `[0, 359]`) |
| `+0x28dc` | `+0x28f4` | `int` | `player_speed` (`7` or `9` deg/frame; `4` on stage select) |
| `+0x28e0` | `+0x28f8` | `float` | `hit_timer` (`>= 1.0f` triggers death) |
| `+0x28e4` | `+0x28fc` | `float` | `player_lean` (`-10.0f..+10.0f`) |
| `+0x28f0` | `+0x2908` | `int[6]` | `best_time[0..5]` (frames; `[gamemode + (hyper ? 3 : 0)]`) |
| `+0x2910` | `+0x2928` | `float` | `beat_pulse` (added to `center_r` in `compose3dframe`) |
| `+0x2914` | `+0x292c` | `float` | `new_record_banner_timer` (`45.0f` on new PB) |
| `+0x2918` | `+0x2930` | `float` | `hud_slide_anim` (`30.0f` on rank-up, `-3.0*delta/frame`) |
| `+0x291c` | `+0x2934` | `float` | `levelup_banner_timer` (`90.0f` on `levelup()`) |
| `+0x2920` | `+0x2938` | `int` | `current_rank` (`0..6`, highest rank ever achieved on stage / updated by `levelup()`) |
| `+0x2924` | `+0x293c` | `int` | `rank_milestone_reached` (`0..6`, current run's rank) |
| `+0x5408` | `+0x5420` | `float` | **`morph_cooldown`** (**wall-movement & wave-timer freeze timer!**) |
| `+0x5458` | `+0x5470` | `float` | `ui_slide` (Game Over slide-in animation) |
| `+0x5464` | `+0x547c` | `int` | `wait_flag` (pauses `wave_timer` until sentinel 20/21 arrives) |
| `+0x5480..+0x5494` | `+0x5498..+0x54ac` | `int[6]` | `rank_threshold[0..5]` = `{600, 1200, 1800, 2700, 3600, 7200}` |
| `+0x5498` | `+0x54b0` | `float` | `bar_start` (lower bound of top-left progress bar) |
| `+0x549c` | `+0x54b4` | `float` | `bar_end` (upper bound of top-left progress bar) |
| `+0x5580` | `+0x5598` | `double` | `skew_factor = 0.479425538604203` (`sin(0.5 rad)`) |

---

# PART 1: Hexagon ↔ Pentagon ↔ Square Morphing & Collision

## 1.1 Exact Morph State Machine (`gameclass::updatevisualeffects` @ `0x4415d0`)

Every frame, `superhex::gamelogic()` calls `gameclass::updatevisualeffects(help)` (`0x470e60`).

### 1.1.1 Cooldown Decrement (`0x44167c..0x4416a6`)
Runs near the **top** of `updatevisualeffects`, **before** the `morph_state` switch:
```cpp
if (morph_cooldown > 0.0f) {        // [game+0x5408] > 0.0f
    morph_cooldown -= delta;        // NOT clamped to 0.0f; stops once <= 0.0f
}
```

### 1.1.2 `morph_state` Switch (`0x4417e1..0x441816`, `0x441915..0x441966`, `0x441a50..0x441aed`, `0x441cf0..0x441d22`)
```cpp
switch (morph_state) { // [game+0x158]
case 1: // Shrink 6->5 or 5->4 (triggered by sentinel 20 @ 0x471bac)
    morph_cooldown = 20.0f;         // 0x44191d: 0x41a00000 — REFRESHED EVERY FRAME!
    side_shrink += 0.1 * delta;     // 0x441915..0x441936 (f64=0.1)
    if (side_shrink >= 1.0) {       // 0x441937 (f64=1.0)
        side_shrink = 0.0;          // 0x441945
        sides -= 1;                 // 0x441950
        morph_state = 0;            // 0x441957
    }
    break;

case 2: // Grow-init 4->5 or 5->6 (triggered by sentinel 21 @ 0x471bc2)
    morph_cooldown = 20.0f;         // 0x441ab6: 0x41a00000
    if (sides > 5) {                // 0x441ac0
        morph_state = 0;            // 0x441ac3 -> 0x441a97
    } else {
        sides += 1;                 // 0x441acd..0x441ada (4->5 or 5->6 IMMEDIATELY)
        side_shrink = 1.0;          // 0x441ac5..0x441ae0 (starts collapsed!)
        morph_state = 3;            // 0x441ad0
    }
    break;

case 3: // Grow animation 4->5 or 5->6 (takes 10 frames: 1.0 -> 0.0)
    morph_cooldown = 20.0f;         // 0x441a50: 0x41a00000 — REFRESHED EVERY FRAME!
    /* falls through to case 5 */
case 5: // Game-Over / Ending grow animation (NO morph_cooldown!)
    side_shrink -= 0.1 * delta;     // 0x441a5a..0x441a7e (f64=0.1)
    if (side_shrink <= 0.0) {       // 0x441a7a (ucomisd 0.0, side_shrink; jb returns)
        side_shrink = 0.0;          // 0x441a8c
        morph_state = 0;            // 0x441a97
    }
    break;

case 4: // Game-Over recovery to 6 sides (triggered @ 0x4717e1 when center_r > 319 && sides <= 5)
    if (sides > 5) {                // 0x441cf6
        morph_state = 0;            // 0x441cf9 -> 0x441a97
    } else {
        sides += 1;                 // 0x441d07..0x441d14
        side_shrink = 1.0;          // 0x441cff..0x441d1a
        morph_state = 5;            // 0x441d0a (NO morph_cooldown!)
    }
    break;
}
```

### 1.1.3 Critical Timing Consequence of `morph_cooldown = 20.0f`
Because `morph_cooldown` is reset to `20.0f` **on every frame** of `morph_state` 1, 2, or 3, and only starts counting down after `morph_state` returns to `0`:
- **Shrink (`6→5` or `5→4`)**: `10` frames (`side_shrink: 0.0 → 1.0`, `morph_state=1`) + `20` frames (`morph_cooldown: 20 → 0`) = **30 frames (0.50 s) total freeze**.
- **Grow (`4→5` or `5→6`)**: `1` frame (`morph_state=2`) + `10` frames (`side_shrink: 1.0 → 0.0`, `morph_state=3`) + `20` frames (`morph_cooldown: 20 → 0`) = **31 frames (~0.52 s) total freeze**.

---

## 1.2 What `morph_cooldown` Does in `superhex::gamelogic()` (`0x4710e0..0x471117`, `0x471afc..0x471bd7`)

When the player is alive (`death_timer == 0`, `death_wall_speed > 1.0f`):

```cpp
// 0x4710e3..0x471117
if (morph_cooldown > 0.0f) {        // [superhex+0x5420] > 0.0f
    wave_timer += delta;            // 0x4710f4..0x471116: cancels the -= delta at 0x472700!
    // SKIPS THE ENTIRE WALL MOVEMENT LOOP (0x471afc..0x471bd7)!
    // ALL WALLS FREEZE COMPLETELY IN PLACE!
} else {
    // 0x471afc..0x471bd7: Advance all active enemies by wall_speed * delta
    double step = (double)wall_speed * delta;
    for (int i = 0; i < num_enemies; i++) {
        int d = (int)((double)enemy[i].dist - step);
        if (d > 0) {
            enemy[i].dist = d;
        } else {
            enemy[i].dist = 0;
            if (enemy[i].side > 9) {                    // 0x471b60: sentinel check
                if (enemy[i].active) {                  // 0x471b65
                    if (enemy[i].side == 20) {          // 0x471b6b -> 0x471bac
                        morph_state = 1;                // shrink
                        wait_flag = 0;                  // [superhex+0x547c] = 0
                    } else if (enemy[i].side == 21) {   // 0x471b70 -> 0x471bc2
                        morph_state = 2;                // grow
                        wait_flag = 0;                  // [superhex+0x547c] = 0
                    } else if (enemy[i].side == 22) {   // 0x471b75 -> 0x471d21
                        rot_burst_state = 1;            // [superhex+0x53f8] = 1 (camera spin burst)
                    }
                }
                enemy[i].active = false;                // 0x471b80
            } else if (enemy[i].width > 0) {            // 0x471b90: trim wall tail into center
                int nw = (int)((double)enemy[i].width - step);
                enemy[i].width = nw;
                if (nw <= 0) enemy[i].active = false;   // 0x471ba8 -> 0x471b80
            }
        }
    }
}
```

**Note on `morph_cooldown` elsewhere:**
- At `0x4722ba` and `0x472cd3` (Hyper Hexagonest climax transition), `morph_cooldown` is set to `180.0f` (`0x43340000`, 3.0s) to freeze walls during the music/palette shift.
- At `0x4716e0..0x471710` (`gamemode == 2`), when `morph_cooldown > 0.0f`, beat pulse is held at a fixed `20.0f` instead of `abs(beat / 3.0)`.

---

## 1.3 Player Movement, Sector Calculation & Collision Detection

### 1.3.1 Player Angle Movement & Wrapping (`superhex::gameinput` @ `0x46d283..0x46d31b`, `0x46d6f8..0x46d770`, `0x46db58..0x46dc5a`)
- `player_angle` (`game+0x28d4`) and `player_next_angle` (`game+0x28d8`) are **integers strictly in `[0, 359]`**, in **board-relative degrees**.
- They are **NEVER rescaled** when `sides` or `side_shrink` changes!
- Input step per frame:
  - Right (`[superhex+0x43]` @ `0x46d6f8`): `player_next_angle = (int)((double)player_angle + (double)player_speed * delta)`, `player_lean = clamp(player_lean - delta, -10.0f, 10.0f)`.
  - Left (`[superhex+0x44]` @ `0x46d297`): `player_next_angle = (int)((double)player_angle - (double)player_speed * delta)`, `player_lean = clamp(player_lean + delta, -10.0f, 10.0f)`.
  - Wrap (`0x46d301..0x46d315`, `0x46db58`): `if (a < 0) a += 360; else if (a >= 360) a -= 360;`.
  - Optional center-snap (`[superhex+0x55a4] != 0`, used by mobile/arcade tap mode @ `0x46db70..0x46dc13`): computes `side_angle = int(360.0 / (sides - side_shrink))` and snaps toward sector midpoint `side_angle / 2`. Disabled on desktop (`[superhex+0x55a4] == 0`).

### 1.3.2 Exact Sector Formula & Collision Loop (`superhex::gamelogic` @ `0x470feb..0x4710cf`, `0x471308..0x471370`)
**Important:** Collision runs **EVERY frame unconditionally** — neither `morph_cooldown > 0` nor `morph_state != 0` disables collision!

```cpp
// 0x470feb..0x471006 — Sector uses integer (360 / sides), NEVER side_angle or side_shrink!
int sector_w   = 360 / sides;               // 60 (hex), 72 (pent), 90 (square)
int cur_sector = player_next_angle / sector_w; // [superhex+0x13c], always in 0 .. sides-1

// 0x47100c..0x4710a2 — Collision check against all active enemies
float hit_min = 145.0f - wall_speed;        // 0x471024 (f32=145.0), 0x47106b
for (int i = 0; i < num_enemies; i++) {
    if (!enemy[i].active) continue;         // 0x471049
    if (enemy[i].side != cur_sector) continue; // 0x471055
    if (enemy[i].dist > 150) continue;      // 0x47105c (0x96)

    if ((float)enemy[i].dist >= hit_min) {  // 0x471073: ucomiss xmm0, xmm1; jb 0x471308
        hit_timer = 1.0f;                   // 0x471080: FATAL FRONT-FACE COLLISION!
    } else if (enemy[i].width > 199) {      // 0x471308 (0xc7): LATERAL SIDE-WALL DEFLECTION!
        // Player rotated sideways into a wall that has already passed 145 - wall_speed.
        // Revert candidate angle back to previous frame's committed angle:
        player_next_angle = player_angle;   // 0x471315..0x471326
        last_move_dir = 0;                  // 0x47131b
        cur_sector = player_angle / sector_w; // 0x47132c..0x471336
        // Re-check loop @ 0x471340..0x47136f:
        // Scans active enemies in cur_sector with dist <= 150, comparing outer xmm0 vs xmm1.
        // Because we only entered 0x471308 when xmm0 < xmm1, 0x471363 (jb) is always taken;
        // side-deflection never kills in the same pass.
    }
}
// 0x47108f..0x47109c — Commit player angle
player_angle = player_next_angle;

// 0x4710a8..0x4710c9 — Trigger death if hit_timer >= 1.0f && death_timer == 0.0f
if (hit_timer >= 1.0f && death_timer == 0.0f) {
    // 0x471598: fadeout music, playef(4), death_timer=1.0f, death_wall_speed=0, flashlight=5.0f
}
```

**Why doesn't the player die during morph in the PC binary even though collision stays active?**
Because every morph wave (`400..407`) spawns its sentinel (`20`/`21`) at `rel_dist = 0` (`abs = 4000`) and its walls at `rel_dist = 800` (`abs = 4800`, 800 units behind). When the sentinel reaches `dist <= 0`, all prior walls have already passed and the new walls are at `dist = 800` — then `morph_cooldown = 20.0f` **freezes them at `dist = 800` for 30–31 full frames**, far outside the `dist <= 150` collision zone!

---

## 1.4 Geometry & Rendering During Morph (`graphicsclass::compose3dframe` @ `0x461d80`)

### 1.4.1 `side_angle` and Polygon Vertices (`0x461d94..0x4620ba`)
```cpp
// 0x461d94..0x461dcc
side_angle = (int)(360.0 / ((double)sides - side_shrink)); // [game+0x15c]
```
For all 4 concentric rings (bg inner `0..sides-1`, bg outer `6..6+sides-1` at `r=20000`, center hole `12..12+sides-1` at `r = center_r + beat_pulse - border`, center outer `18..18+sides-1` at `r = center_r + beat_pulse`):
```cpp
int ang = (int)board_rot;   // 0x461de2
for (int i = 0; i < sides; i++) {
    // Vertex i placed at angle `ang` (mod 360)
    // Next angle:
    ang = (ang + side_angle) % 360; // 0x461e0c..0x461e57
}
```
- **Visual effect:** Sectors `0 .. sides-2` each span `side_angle` degrees (widening smoothly from `60° → 72°` during `6→5` shrink, or narrowing `72° → 60°` during `5→6` grow).
- The **last sector (`i = sides-1`, connecting vertex `sides-1` back to vertex `0`)** spans the remainder `360 - (sides-1) * side_angle`:
  - During `6→5` shrink (`side_shrink: 0.0 → 1.0`): sector `5` smoothly collapses `60° → 0°`, then `sides` becomes `5` and `side_shrink` resets to `0.0` (seamless!).
  - During `4→5` grow (`sides` immediately becomes `5`, `side_shrink: 1.0 → 0.0`): sector `4` starts at `0°` (`360 - 4*90 = 0°`) and smoothly opens up `0° → 72°`!

### 1.4.2 Player Triangle Position During Morph (`0x4620d6..0x4623e4`)
```cpp
// 0x4620d6..0x462159 — Uses raw player_angle + board_rot (NO side_angle / side_shrink!)
int world_a = superRemainder((double)(player_angle + board_rot), 360);
double orbit_r = (double)(center_r + beat_pulse + 14.0f);
px = (int)(cos_lut[world_a] * orbit_r);
py = (int)(sin_lut[world_a] * orbit_r);

// Triangle tip + base vertices (radius = 8.0, angles a0, a0+120, a0+240):
int tri_a0 = (int)superRemainderf((double)((float)world_a - 4.0f * player_lean + 360.0f), 360);
```
Because `player_angle` stays in `[0, 360)` and the player triangle simply orbits at `player_angle + board_rot`, the triangle never teleports or glitches during morph.

### 1.4.3 Wall Vertices & Last-Lane Clamping (`0x4629e8..0x462f78`)
```cpp
// 0x4629e8..0x4629ff — Highlighted lane uses (360 / sides), NOT side_angle
int player_sector = player_angle / (360 / sides); // [game+0x124]

for (int i = 0; i < num_enemies; i++) {
    if (enemy[i].dist >= max_draw_dist || !enemy[i].active) continue;
    int s = enemy[i].side;
    if (s >= sides) continue;               // 0x462a65: culls sentinels & lane 4 after 5->4!

    // Step angle s+1 times from (int)board_rot by side_angle (0x462a75..0x462aca):
    int a_start = ((int)board_rot + s * side_angle) % 360;
    int a_end   = ((int)board_rot + (s + 1) * side_angle) % 360;

    // CRITICAL CLAMP FOR CLOSING LANE (0x462ad0..0x462ad7 -> 0x462d60):
    if (s == sides - 1) {
        a_end = (int)board_rot;             // Closes cleanly onto vertex 0!
    }

    // +0.3 deg anti-seam overlap in tenths of a degree (0x462ae3..0x462af7):
    int a_end_10 = a_end * 10 + 3;
    if (a_end_10 > 3599) a_end_10 -= 3597;  // (0xe0f / 0xe0d)

    // Radial mapping (0x462b4a..0x462b73): r_in = center_r + beat_pulse + (dist / 5), r_out = r_in + (width / 5)
    // Color: if (s == player_sector) slot 6 + (s & 1), else slot 2 + (s & 1)
}
```

---

## 1.5 Exact Morph Waves `400..407` (`gameclass::generatewave` @ `0x421bc0`)

`addenemy(side, rel_dist, width, 0)` (`0x421a20`) stores `dist = 4000 + rel_dist` (`0xfa0`) verbatim **without** applying `side %= sides`.

| Wave ID | Binary Addr | Triggered When (`gamelogic` @ `0x47298a..0x472a7e`) | Sentinel | Walls `(side, rel_dist [abs], width)` | `wave_timer` | `wait_flag` | Open Lane(s) After Morph |
|---:|---|---|---|---|---:|---:|---|
| **400** (`0x190`) | `0x425c68` (tail `0x42327c`) | `sides == 6` (50%) | `(20, 0 [4000], 1)` | `(0, 800 [4800], 200)`, `(1, 800, 200)`, `(2, 800, 200)`, `(4, 800, 200)` | `5.0f` | `1` | Lane **`3`** (of 5) |
| **401** (`0x191`) | `0x42afe0` (tail `0x42327c`) | `sides == 6` (50%) | `(20, 0 [4000], 1)` | `(0, 800 [4800], 200)`, `(2, 800, 200)`, `(3, 800, 200)`, `(4, 800, 200)` | `5.0f` | `1` | Lane **`1`** (of 5) |
| **402** (`0x192`) | `0x432258` (tail `0x42327c`) | `sides == 5` (25%) | `(20, 0 [4000], 1)` | `(0, 800 [4800], 200)`, `(1, 800, 200)`, `(2, 800, 200)`, `(4, 800, 200)` | `5.0f` | `1` | Lane **`3`** (of 4; lane `4` culled once `sides==4`) |
| **403** (`0x193`) | `0x42303a` | `sides == 5` (25%) | `(20, 0 [4000], 1)` | Identical to `402`: `(0, 800, 200)`, `(1, 800, 200)`, `(2, 800, 200)`, `(4, 800, 200)` | `5.0f` | `1` | Lane **`3`** (of 4) |
| **404–405** | *(no case)* | `405` @ `0x472a29` if `sides==3` (unreachable) | none | falls through to `0x4221b0` (no-op) | unchanged | unchanged | — |
| **406** (`0x196`) | `0x42cad8` (tail `0x4232a4`) | `sides == 4` (100%) | `(21, 0 [4000], 1)` | 3 rings on lanes **`0, 1, 2, 3`** at `rel_dist = 800, 1200, 1600` (`4800, 5200, 5600`), `width = 200` (12 walls) | `5.0f` | `1` | **ONLY newly opened lane `4`** (all 4 old square lanes are blocked!) |
| **407** (`0x197`) | `0x4304b8` (tail `0x42d13a -> 0x4232a4`) | `sides == 5` (50%) | `(21, 0 [4000], 1)` | 3 rings on lanes **`0, 1, 2, 3, 4`** at `rel_dist = 800, 1200, 1600` (`4800, 5200, 5600`), `width = 200` (15 walls) | `5.0f` | `1` | **ONLY newly opened lane `5`** (all 5 old pentagon lanes are blocked!) |

**Note on `wave_timer` scaling (`0x4221b0 -> 0x42703b`):** All `400..407` jump to `0x4221b0`, which scales `wave_timer = (5.0f * 20.0f) / wall_speed` (~3–4 frames), and `wait_flag = 1` pauses `wave_timer` until sentinel `20`/`21` reaches `dist <= 0`. Then `morph_cooldown = 20.0f` freezes both walls and `wave_timer` for 30–31 frames!

**Stage 0 wave selection during active shrink (`0x472a83..0x472a95`):** If `morph_state == 1`, `gamelogic` uses `effective_sides = sides - 1` when picking non-morph waves.

---

## 1.6 Root-Cause Audit: Why Our GBA Port Felt "Instant / Glitched / 100% Fatal"

Comparing `src/game.c` and `src/waves.c` against the disassembly reveals **4 concrete bugs** (note: `waves.c` lines `275..305` wall tables for `400..407` actually match the binary!):

1. **CRITICAL VISUAL COLLAPSE BUG (`src/game.c:1024-1028`, `morph_vertex_angle()`):**
   ```c
   s32 denom = (sides << 8) - s_side_shrink_q8;  // Q8 (~1408 for 5.5)
   s32 step_q8 = (ANGLE_MAX << 8) / denom;       // Q8 / Q8 = Q0 (~93), NOT Q8!
   return (world_ang_512 + ((i * step_q8) >> 8)) & ANGLE_MASK; // shifts Q0 right by 8 -> 0..1!
   ```
   Dividing `ANGLE_MAX << 8` (Q8) by `denom` (Q8) produces a **Q0** integer (`~93`), and then `>> 8` divides it by `256` again, yielding **`0, 0, 0, 1, 1, 1`** out of `512`! For all 10 frames of morphing, **every vertex, wedge, and wall collapses into a 1-degree sliver**, making the morph look completely broken/instant!
   - **Fix:** `s32 step_q8 = (ANGLE_MAX << 16) / denom;` (or `(world_ang_512 + (((i * ANGLE_MAX) << 8) / denom)) & ANGLE_MASK`). Also clamp `s1` of the closing wall (`s0 == sides - 1`) to vertex `0` (already `s1 = 0`, which automatically matches `a_end = board_rot`!).

2. **CRITICAL MISSING `morph_cooldown` WALL-FREEZE (`src/game.c:407-465`):**
   Our GBA port has **zero wall-freeze (`morph_cooldown = 20`)**. In `406` (`4→5`) and `407` (`5→6`), **every existing lane (`0..3` or `0..4`) is 100% blocked** by 3 wall rings starting at `dist = 800`, and the only safe lane (`4` or `5`) does not even exist until the morph starts! Without the 30-frame (`10` morph + `20` cooldown) wall freeze, walls at `dist = 800` rush straight into the player (`dist = 150`) in ~20 frames while the collapsed board bug hides the new lane — guaranteeing death!
   - **Fix:** Implement exact `s_morph_cooldown`:
     - Decrement `if (s_morph_cooldown > 0) s_morph_cooldown--;` at the start of update.
     - On `morph_state` 1, 2, or 3, set `s_morph_cooldown = 20;` every frame.
     - When `s_morph_cooldown > 0`, **skip decrementing `w->dist` for all walls AND pause `waves_update()` wave timer**.

3. **PREMATURE NEXT-WAVE SPAWN ON GROW (`src/game.c:434-439`):**
   On sentinel `21`, `game.c` immediately calls `waves_on_sentinel(21)` (clearing `s_wait_flag = 0`), and without `morph_cooldown` pausing `wave_timer`, the `raw_timer = 5` (~3 frames) expires **mid-morph** and spawns the next wave on top of the morphing transition! Fixing Bug #2 (pausing `waves_update` while `s_morph_cooldown > 0`) solves this completely.

4. **COLLISION SIDE-BOUNCE EDGE CASE (`src/game.c:455-464`):**
   In the binary (`0x471076 -> 0x471308`), side-deflection does **not** require `cur_side != old_side` — it triggers whenever `w->dist < 145 - wall_speed && w->width > 199` on the candidate sector, reverting `player_next_angle = player_angle` (which prevents sliding sideways into a passing wall even if already near the seam).

---

# PART 2: In-Game HUD & Game Over Exact Geometry (`768×480` Baseline)

## 2.1 Drawing Primitives & Precomputed Constants

### `graphicsclass::initgfx()` (`0x46799b..0x467c94`) Baseline `768×480` Table
- `gfx+0x1fc + 4*n` = `toY[n] = n`; `gfx+0x119c + 4*n` = `toX[n] = n`; `gfx+0x213c..0x2168` = `0` at baseline `768×480`.
- Key fields: `W = 768` (`+0x00`), `H = 480` (`+0x04`), `W/2 = 384` (`+0x08`), `tab_h = 30` (`+0x6c`), `line_half_t = 1` (`+0x94`), `deep_r_top = 129` (`+0x98`), `time_r_top = 234` (`+0x9c`), `hyper_r_top = 334` (`+0xa0`), `deep_r_bot = 101` (`+0xa4`), `time_r_bot = 211` (`+0xa8`), `hyper_r_bot = 311` (`+0xac`), `deep_h = 50` (`+0xb4`), `go_cs_dy = 18` (`+0xbc`), `digit_w = 35` (`+0xc0`), `lvlup_h = 72` (`+0xcc`), `go_deep_h = 45` (`+0xd8`), `go_last_y = 162` (`+0xe0`), `go_left_bot = 300` (`+0xe4`), `go_best_y = 252` (`+0xe8`), `go_next_y = 242` (`+0xec`), `go_icon_y = 195` (`+0xf0`), `go_icon_r = 25` (`+0xf4`), `go_icon_thick = 5` (`+0x124`), `go_sec_nudge = 3` (`+0x13c`).

### Polygon Helpers
- **`drawguipoly(gfx, x0, y0, x1, y1, x2, y2, x3, y3)`** (`0x4430d0`): solid **black** (`col = -1`) quad through `(x0,y0)→(x1,y1)→(x2,y2)→(x3,y3)`.
- **`drawline(gfx, x1, y1, x2, y2, col)`** (`0x4422e0`): quad with `half = gfx+0x94 = 1`:
  `(x1-1, y1-1) → (x1-1, y2+1) → (x2+1, y2+1) → (x2+1, y2-1)` — for a horizontal line `y1 == y2 == y`, draws a **2px-tall solid bar** (`y-1 .. y+1`, width `(x2 - x1 + 2)`).
- **`drawskewpoly_left(gfx, x1, y1, x2, y2)`** (`0x442dc0`):
  `skew = (int)((y2 - y1) * 0.479425538604203)` (`game+0x5580 = sin(0.5)`).
  Solid black (`-1`) parallelogram:
  - Top-left `(x1 - skew, y1)` → Bottom-left `(x1, y2)` → Bottom-right `(x2 + skew, y2)` → Top-right `(x2, y1)`.
  - When `gfx+0x2754 != 0` (`drawborder`, active on Hexagoner / Hyper Hexagoner), `drawskewpoly_left_border` (`0x442b40`) first draws a `±2px` expanded quad in **palette slot `7`** behind it.
- **`drawskewpoly_center(gfx, x1, y1, x2, y2, dir)`** (`0x4200e0` / `0x4430a0`):
  `skew = (int)((y2 - y1) * 0.479425538604203 * dir)`.
  - Top-left `(x1, y1)` → Bottom-left `(x1 - skew, y2)` → Bottom-right `(x2 + skew, y2)` → Top-right `(x2, y1)` (`dir = +1` widens downward `/ \`; `dir = -1` widens upward `\ /`).

---

## 2.2 In-Game Top-Left HUD Box & Level Progress Line (`gamemode >= 0 && death_timer == 0`)

Checked in strict priority order in `drawgui_shapes` (`0x44b6a0`) and `drawgui_text` (`0x44fe54`):

### Priority 1: `levelup_banner_timer > 0.0f` (`game+0x291c`, `90.0f` = 1.50 s on rank-up)
- **Shape (`0x44b6b4..0x44b743`):**
  Let `w = len(rank_name, scale=2) + 30` (measured for `"LINE"`, `"TRIANGLE"`, `"SQUARE"`, `"PENTAGON"`, or `"HEXAGON"` @ `0x44cb60..0x44ceaf`).
  - `drawguipoly(w + 23, 0,  w, 72,  0, 72,  0, 0)` — **72px tall**, `23px` right slant `/`, solid black.
  - Decrements `levelup_banner_timer -= delta` inside `drawgui_shapes` (`0x44b748..0x44b76a`).
- **Text (`0x44fe68..0x44ffaf`, `0x450898..0x45093f`):**
  - `"LEVEL UP"` via `print(x=15, y=4)` (scale 1)
  - `getlevel(current_rank)` via `bigprint(x=15, y=24, scale=2)`
  - Color blinks every 8 frames (`((int)(levelup_banner_timer * 0.125f)) & 1`): **`(255,255,255)`** vs **`(164,164,164)`**.
- **Progress line:** **NOT drawn.**

### Priority 2: `new_record_banner_timer > 0.0f` (`game+0x2914`, `45.0f` = 0.75 s when beating `best_time`)
- **Shape (`0x44bd28..0x44bdc4`):**
  Let `w = len("NEW RECORD", scale=2) + 30`.
  - `drawguipoly(w + 23, 0,  w, 50,  0, 50,  0, 0)` — **50px tall**, `23px` right slant `/`, solid black.
- **Text (`0x451780..0x45182b`, `0x452860`):**
  - `"NEW RECORD"` via `bigprint(x=15, y=4, scale=2)`, blinking every 8 frames (`(255,255,255)` vs `(164,164,164)`).
- **Progress line:** **NOT drawn.**

### Priority 3: Normal Gameplay (`levelup_banner_timer <= 0 && new_record_banner_timer <= 0`)
**Every branch (3A, 3B, and 3C) draws BOTH the black box AND the level progress line!**

#### Which text & progress range is shown? (`0x44c4e8..0x44c594`, `0x44ced8`, `0x44d1a0`, `0x452b29`, `0x4558f1`, `0x4551c0`)

| Case | Condition | Top-Left Text (`scale=1`, white `(255,255,255)`) | Progress Bar `[bar_start, bar_end]` |
|---|---|---|---|
| **3A** | **`current_rank <= 4`** (stage NOT yet beaten to 60s — **EVEN IF `best_time > 0`!**) | **`getlevel(rank_milestone_reached)`** (`"POINT"`, `"LINE"`, `"TRIANGLE"`, `"SQUARE"`, `"PENTAGON"`, `"HEXAGON"`) | At stage start (`0x46d580..0x46d5a3`): **`[0, rank_threshold[current_rank]]`** (i.e. `0→10s` if fresh save, `0→20s` if PB 10–19s, `0→30s` if PB 20–29s, `0→45s` if PB 30–44s, `0→60s` if PB 45–59s). Whenever `levelup(r)` fires (`0x441510`): **`[rank_threshold[r-1], rank_threshold[r]]`** (`10→20s`, `20→30s`, `30→45s`, `45→60s`). |
| **3B** | **`current_rank >= 5`** (stage already beaten ≥60s) **AND `score < best_time`** | **`"BEST: " + getbest()`** (e.g. `"BEST: 79:59"`) | At stage start (`0x46d594 -> 0x46e660`): **`[0, best_time]`** (progress toward beating PB!). |
| **3C** | **`current_rank >= 5`** **AND `score == best_time`** (actively beating PB after 45f banner ends) | **`"NEW RECORD"`** | Set every frame (`0x44c527..0x44c540`): **`[0, score]`** → `barprogress() == 1.0f` (**100% full**!). |

> **Important Correction vs. Our Current `src/game.c:1138-1148`:**
> In the PC binary, **`"BEST: XX:XX"` is ONLY shown when `current_rank >= 5` (i.e., `best_time >= 60s`)!** When `0 < best_time < 60s`, the PC game STILL shows `"POINT"` / `"LINE"` / `"TRIANGLE"` / `"SQUARE"` / `"PENTAGON"` — NOT `"BEST: XX:XX"`!

#### Exact Top-Left Box & Progress Line Coordinates (`0x44c594..0x44c6af`, `0x452c0b..0x452c52`)
Let `text_w = len(label, scale=1)` and `slide = hud_slide_anim` (`30.0f → 0.0f` at `-3.0/frame` on rank-up):
- **Black Box (`0x44c5f5`):**
  ```
  drawguipoly(
      x0 = (int)(text_w + 53 + slide), y0 = 0,     // 53 = 30 + 23 (toY[30] + toY[23])
      x1 = (int)(text_w + 30 + slide), y1 = 32,    // 32 = 30 + 2  (tab_h + toY[2])
      x2 = 0,                          y2 = 32,
      x3 = 0,                          y3 = 0
  )
  ```
- **Text (`0x452c0b..0x452c52`):**
  `print(x = (int)(15 + slide), y = 4, label, 255, 255, 255, centered=false)`
- **Progress Line (`0x44c5fa..0x44c6aa`):**
  - `y = 30 - 3 = 27` (spans `y = 26..28`, **2px thick** via `drawline` with `half = 1`)
  - **Track (background line, `0x44c63b`):**
    `drawline(x1 = 18, y1 = 27, x2 = text_w + 16, y2 = 27, col = slot 1 [bg2])`
    *(Note: `x2 = text_w + 18 - 2 = text_w + 16`; with `drawline`'s `±1` endpoint padding, visual span is `x = 17 .. text_w + 17`, total width `text_w`.)*
  - **Fill (foreground line, `0x44c659..0x44c6aa`):**
    ```cpp
    float p = barprogress(); // 0x441550: ofClamp((score - bar_start) / (bar_end - bar_start), 0.0f, 1.0f)
    int fill_x2 = (int)(18.0f + p * (float)(text_w - 2));
    drawline(x1 = 18, y1 = 27, x2 = fill_x2, y2 = 27, col = slot 7 [border/bright]);
    ```
  - **Note:** The progress line does **NOT** shift with `hud_slide_anim` (only the box and text slide by `+slide`).

---

## 2.3 In-Game Top-Right Stepped Box (`TIME` / `HYPER MODE`) (`0x44b76b..0x44b8a8`, `0x44ffc8..0x450283`)

The top-right HUD is rendered as **TWO overlapping solid-black (`-1`) `drawguipoly` trapezoids** whose left edges grow leftward as the seconds digit count grows (`1`, `2`, `3` digits):

Let `sec = (int)score / 60`, `digits = strlen(to_string(sec))`, and **`shift = (digits - 1) * 35`** (`gfx+0xc0 = 35`).

### Exact Polygon Vertices (`768×480` Baseline)
1. **Poly 1 — Left Shallow Label Strip (`y = 0..32`, height `32px`, `23px` `\` slant)** (`0x44b815..0x44b858`, `0x44c140`):
   - **Normal Mode (`hyper == 0`, `"TIME"`):**
     ```
     Top-left:     (534 - shift,  0)   // 768 - 234 - shift
     Bottom-left:  (557 - shift, 32)   // 768 - 211 - shift  (slant = +23px)
     Bottom-right: (768,         32)
     Top-right:    (768,          0)
     ```
   - **Hyper Mode (`hyper == 1`, `"HYPER MODE"`):** *(100px wider to the left!)*
     ```
     Top-left:     (434 - shift,  0)   // 768 - 334 - shift
     Bottom-left:  (457 - shift, 32)   // 768 - 311 - shift  (slant = +23px)
     Bottom-right: (768,         32)
     Top-right:    (768,          0)
     ```
2. **Poly 2 — Right Deep Timer Box (`y = 0..52`, height `52px`, `28px` `\` slant)** (`0x44b85d..0x44b8a3`):
   ```
   Top-left:     (639 - shift,  0)   // 768 - 129 - shift
   Bottom-left:  (667 - shift, 52)   // 768 - 101 - shift  (slant = +28px)
   Bottom-right: (768,         52)
   Top-right:    (768,          0)
   ```
   *(Notice the step-down transition: at `y = 32`, Poly 2's left edge passes through `x ≈ 656 - shift`, creating the clean L-shaped notch right between `"TIME"` / `"HYPER MODE"` and the large seconds digits!)*

### Exact Top-Right Text Positions, Scales & Colors (`0x450068..0x45020a`, `0x451280`)
| Element | Call | X (`768×480`) | Y (`768×480`) | Scale | Color RGB |
|---|---|---|---:|---:|---|
| `"TIME"` or `"HYPER MODE"` | `rprint` (right-aligned) | `645 - shift` (`768 - 163 + 40 - shift`) | `4` | `1` | `(255, 255, 255)` |
| Seconds (`"79"`) | `rbigprint` (right-aligned) | `709` (`768 - 173 + 80 + 34`) | `4` | `2` | `(215, 215, 215)` (`0xd7`) |
| Sub-seconds (`":59"` = `score % 60`, `00..59`) | `print` (left-aligned) | `713` (`768 - 173 + 38 + 80`) | `22` | `1` | `(215, 215, 215)` (`0xd7`) |

> **Subtle Detail:** The PC binary displays `superRemainder(score, 60)` (`00..59` sixtieths of a second!), NOT `00..99` hundredths! (And seconds/sub-seconds are **light gray `(215,215,215)`**, slightly dimmer than the pure white `(255,255,255)` `"TIME"` / `"HYPER MODE"` label.)

---

## 2.4 Game Over Boxes & `drawlevel()` Rank Icon (`death_timer > 1.0f && center_r > 299`)

All Game Over panels slide in via `slide_x = (int)(60.0f * ui_slide)` (`ui_slide` decays to `0.0f`), and on **Hexagoner (`gamemode == 1`)**, `drawborder = 1` (`0x44cd18`) adds a 2px `slot 7` orange border around every `drawskewpoly_*`.

### Right-Side Stepped `LAST` & `BEST` Boxes (`0x44bae8..0x44bc2d`, `0x44bdd0..0x44be5b`, `0x44c3a0..0x44c4db`)
Each uses **TWO overlapping `drawskewpoly_left(gfx, x1, y1, x2, y2)`** calls (creating stepped boxes just like the in-game `TIME` box!):

1. **`LAST` Shallow Strip (`0x44bae8..0x44bb48`):**
   - `drawskewpoly_left(x1 = 431 + slide_x, y1 = 157, x2 = 768, y2 = 192)` *(h = 35px, skew = 16px → top-left `415`, bottom-left `431`)*
2. **`LAST` Deep Digits Box (`0x44bbb3..0x44bc2d`):**
   - `drawskewpoly_left(x1 = 674 - 35*last_digits + slide_x, y1 = 157, x2 = 768, y2 = 207)` *(h = 50px, skew = 23px → top-left `651 - 35*d`, bottom-left `674 - 35*d`)*
   - Text (`0x44f637..0x44f80a`):
     - `"LAST"`: `print(x = 436 + slide_x, y = 162, white)`
     - Seconds: `rbigprint(x = 679 + slide_x, y = 159, (215,215,215), scale=2)`
     - `":ff"`: `print(x = 683 + slide_x, y = 177, (215,215,215), scale=1)`
3. **`BEST` / `NEW RECORD` Shallow Strip (`0x44bdd0..0x44be5b` & `0x44c3a0..0x44c3e5`):**
   - `drawskewpoly_left(x1 = 463 + slide_x, y1 = 247, x2 = 768, y2 = 282)` *(h = 35px, skew = 16px → top-left `447`, bottom-left `463`)*
   - If `score == best_time` (New Record): **NO deep box**; prints `"NEW RECORD"` at `(x = 488 + slide_x, y = 252, white)` (`0x45c904`).
   - If `score < best_time`: draws **`BEST` Deep Digits Box (`0x44c461..0x44c4db`)**:
     - `drawskewpoly_left(x1 = 704 - 35*best_digits + slide_x, y1 = 247, x2 = 768, y2 = 297)` *(h = 50px, skew = 23px → top-left `681 - 35*d`, bottom-left `704 - 35*d`)*
     - Text (`0x451371..0x451530`): `"BEST"` at `(x = 468 + slide_x, y = 252, white)`, seconds `rbigprint(x = 709 + slide_x, y = 249, (215,215,215), scale=2)`, `":ff"` `print(x = 713 + slide_x, y = 267, (215,215,215), scale=1)`.

### Left `LEVEL X` Banner (`0x44be60..0x44bec9`, `0x44f907..0x44fbd6`, `0x451e08..0x451f00`)
- **Shape (`0x44be60..0x44bec9`):**
  `drawskewpoly_left(x1 = -slide_x, y1 = 157, x2 = 340 - slide_x, y2 = 300)`
  *(h = 143px, skew = `int(143 * 0.4794255) = 68px` → top-right `(340, 157)`, bottom-right `(408, 300)`!)*
- **Text:**
  - `"LEVEL " + (current_rank + 1)` (`1..6`): `bigprint(x = 130 - len/2 - slide_x, y = 162, white, scale=2)` (`0x44f99e..0x44fa6e`).
  - Rank name (`getlevel(current_rank)`): `rprint(x = 130 + len/2 - slide_x, y = 207, white, scale=1)` (`0x44faa5..0x44fb1b`).
  - If `current_rank <= 4` (`0x451e08..0x451f00`):
    - `"NEXT LEVEL AT"` at `(x = 140 - slide_x, y = 242, white)`
    - `rankuptime(current_rank)` (`"10 SECONDS"`, `"20 SECONDS"`, `"30 SECONDS"`, `"45 SECONDS"`, `"60 SECONDS"`) at `(x = 200 - slide_x, y = 267, white)`
  - If `current_rank >= 5` (`0x44fb46..0x44fbd6`):
    - `"STAGE COMPLETE"` at `(x = 135 - slide_x, y = 254, white)`

### Rotating Rank Icon: `gameclass::drawlevel(gfx, cx, cy, rank, rot, radius)` (`0x420180..0x42066a`)
Called at `0x44ca00..0x44ca9d` (or `0x44cd28..0x44cd59` clamped to `rank = 5` if `current_rank > 5`):
- **Center:** `cx = (130 + len("LEVEL X", 2)/2 + 73) - slide_x`, `cy = 195` (`gfx+0xf0`), `radius = 25` (`gfx+0xf4`), `rot = (int)board_rot` (rotates live with the background!), **color = palette slot `7`**.
- **Exact Geometry (`n = rank + 1`, `1..6`):**
  - **`n == 1` (Rank 0 = POINT, `0x4204c0..0x420665`):** Filled rotating square/diamond of radius `radius / 4` (`25 / 4 = 6px`), vertices at angles `rot, rot+90, rot+180, rot+270`.
  - **`n == 2` (Rank 1 = LINE, `0x420330..0x4204bf`):** Rotating bar of radius `25px` (diameter `50px`), drawn as 2 opposite radial wedges from `rot` to `rot+180` with `5°` angular thickness (`+5°`).
  - **`n == 3..6` (Ranks 2..5 = TRIANGLE / SQUARE / PENTAGON / HEXAGON, `0x4201ca..0x420318`):** **Hollow rotating `n`-gon ring** with inner radius `r = 25px` and outer radius `r + 5 = 30px` (`gfx+0x124 = 5`), drawn as `n` quads of step `360 / n` degrees.

### Bottom Center Game Over Bar (`0x44caaf..0x44cb50`)
- `drawskewpoly_center(x1 = 384 - half_w, y1 = 445 + 15*ui_slide, x2 = 384 + half_w, y2 = 480 + 15*ui_slide, dir = +1)` — flat-bottom trapezoid (`/` left, `\` right).

---

## 2.5 GBA (`240×160`) Exact Proportional Scaling Summary

Scaling `768×480` → `240×160` (`×0.3125` X, `×0.3333` Y):
- **Top-left normal HUD box:** height `11px` (`y=0..11`), right slant `7px` (`x0 = text_w + 17`, `x1 = text_w + 10`), text at `(5, 1)`, progress line at `y = 9` (1px tall, track `slot 1` / fill `slot 7`, `x = 6 .. text_w + 5`).
- **Top-left `LEVEL UP` banner (`90f`):** height `24px`, `y=0..24`, `"LEVEL UP"` + big rank name blinking white/gray every 8 frames (no progress bar).
- **Top-left `NEW RECORD` banner (`45f`):** height `17px`, `y=0..17`, big `"NEW RECORD"` blinking white/gray every 8 frames (no progress bar).
- **Top-right stepped HUD box:**
  - Poly 1 (shallow strip): `y = 0..11`, slant `+7px`; `x_top = (is_hyper ? 136 : 167) - 11*(digits-1)` to `240`.
  - Poly 2 (deep box): `y = 0..18`, slant `+9px`; `x_top = 200 - 11*(digits-1)` to `240`.
  - Text: `"TIME"` / `"HYPER MODE"` right-aligned in white `(255,255,255)` at `y = 1`; seconds `big` right-aligned in `(215,215,215)` at `y = 1`; `":ff"` small in `(215,215,215)` at `y = 8`.
- **Game Over stepped `LAST` & `BEST` boxes:** Same two-polygon stepped silhouette (`y=52..64` shallow + `y=52..69` deep for `LAST`; `y=82..94` shallow + `y=82..99` deep for `BEST`, omitting deep box on `NEW RECORD`), and rotating hollow `drawlevel()` icon in `slot 7` (`r = 8px`, thickness `2px`) inside the left `LEVEL X` banner (`y = 52..100`, top-right `x = 106`, bottom-right `x = 128`).
