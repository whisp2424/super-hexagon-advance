# Super Hexagon — Level Logic, Speeds, Timing & Wave Specification

Reverse-engineered (read-only) from the unstripped local Linux x86-64 binary:
`~/.local/share/Steam/steamapps/common/Super Hexagon/SuperHexagon`
(ELF 64-bit LSB, BuildID `2fc0d42e8a4faf6507f27108c4c356208e29508b`).

All wave definitions were verified by executing the actual x86-64 machine code of `gameclass::generatewave(int)` (`0x421bc0`–`0x440a90`) in a Capstone-based emulator across all `ofRandom` branches. All frame/second conversions assume the nominal **60 fps** tick (`expectedFrameDelta = 1.0`, `1/60 s = 16.667 ms`).

---

## 1. Units, Coordinate Space & `wall_speed`

### Raw Enemy & Geometry Units

From `gameclass::addenemy(int lane, int dist_offset, int thickness, int type)` (`0x421a20`), `superhex::gamelogic()` (`0x470df0`), and `graphicsclass::compose3dframe()` (`0x461d80`):

- **Spawn distance**: `enemy.dist = 4000 + dist_offset` (`add edx, 0xfa0`).
- **Per-frame movement (normal play)** (`0x471b0a`):
  ```c
  // Decrements raw dist by wall_speed * 1.0 (NOT wall_speed * 5)!
  enemy.dist = (int)((double)enemy.dist - (double)wall_speed * expectedFrameDelta);
  ```
  *(During the post-death rewind at `0x47161b`, raw `dist` instead decrements by `5.0 * expectedFrameDelta * rewind_speed`.)*
- **Screen-space radius** (`0x462b4a`, signed integer division by `5`):
  ```c
  radius = center_radius + pulse + (enemy.dist / 5);
  // center_radius = [game+0xf4] = 40 (0x28)
  ```
  - At spawn `dist = 4000`: `radius = 40 + 800 = 840` (off-screen).
  - At collision `dist = 150`: `radius = 40 + 30 = 70` (player triangle tip).
- **Hyper-mode elapsed-time offset** (`0x471157`–`0x471177` & `0x4712d8`–`0x4712fa`):
  - When `hyper == true` (`[game+0x5460]`), `gamelogic()` **temporarily adds `3600.0` frames (`60.0 s`)** to `elapsed` (`[game+0x287c]`) before running wave selection, speed ramps, rotation mode selection, and palette switches, then subtracts `3600.0` at the end.
  - Thus Hyper stages begin immediately in the `elapsed >= 3600` (`60 s`) tier.
- **Wave timer scaling** (`gameclass::generatewave` epilogue, `0x427030`–`0x427062`):
  ```c
  if (wave_timer >= 0.0f && wall_speed != 0.0f) {
      wave_timer = (wave_timer * 20.0f) / wall_speed;
  }
  ```
  - Every `raw_timer` stored in `generatewave` is in **frames at reference `wall_speed = 20.0`**.
  - Because `wave_timer = (raw_timer * 20.0) / wall_speed`, the **raw distance** advanced per wave is constant: `raw_wave_dist = raw_timer * 20`.
- **Sentinel lanes** (checked when `enemy.dist <= 0` at `0x471b60`–`0x471bd6`):
  - `lane == 20` (`0x14`): triggers `morph_state = 1` (`sides` decrements `sides--` over 10 frames) and clears `wait_flag = 0` (`[game+0x5464]`).
  - `lane == 21` (`0x15`): triggers `morph_state = 2` (`sides` increments `sides++` over 10 frames) and clears `wait_flag = 0`.
  - `lane == 22` (`0x16`): triggers extended draw distance / pull-back pulse (`[game+0x53e0] = 1`, sets `max_draw_dist = 100000` while ramping `[game+0x53e8]` `0 → 400 → 0` at `±20/frame`).

### `wall_speed` Table & Ramps (All 6 Stages)

Note: `wall_speed` (`[game+0x28c0]`) ramps by **`+1.0 * expectedFrameDelta` once per wave trigger** (when `wave_timer <= 0`), not once per frame.

| Stage | Name | `base` / `hyper` | Start `wave_index` | Start `wall_speed` | Wave `12..29` ramp | Wave `30+` ramp | `elapsed > 3600` (`60s+`) | `4000 → 150` time @ 60 fps | `2000 → 150` (visible) | `1500 → 150` |
|---:|---|---|---:|---:|---|---|---|---|---|---|
| `0` | **HEXAGON** | `0` / `false` | `0` | `22.0` | `+1/wave` → `25.0` | `+1/wave` → `28.0` | `+1/wave` → `33.0` | `175.0f` (**`2.917 s`**) → `137.5f` (**`2.292 s`**) → `116.7f` (**`1.944 s`**) | `1.402 s` → `1.101 s` → `0.934 s` | `1.023 s` → `0.804 s` → `0.682 s` |
| `1` | **HEXAGONER** | `1` / `false` | `0` | `24.0` | `+1/wave` → `28.0` | `28.0` | `+1/wave` → `33.0` | `160.4f` (**`2.674 s`**) → `137.5f` (**`2.292 s`**) → `116.7f` (**`1.944 s`**) | `1.285 s` → `1.101 s` → `0.934 s` | `0.938 s` → `0.804 s` → `0.682 s` |
| `2` | **HEXAGONEST** | `2` / `false` | `0` | `35.0` | `35.0` | `35.0` | `40.0` (immediate set) | `110.0f` (**`1.833 s`**) → `96.25f` (**`1.604 s`**) | `0.881 s` → `0.771 s` | `0.643 s` → `0.562 s` |
| `3` | **HYPER HEXAGON** | `0` / `true` | `31` (`0x1f`) | `33.0` | — | `33.0` | `33.0` (starts in tier) | `116.7f` (**`1.944 s`**) | `0.934 s` | `0.682 s` |
| `4` | **HYPER HEXAGONER** | `1` / `true` | `51` (`0x33`) | `33.0` | — | `33.0` | `33.0` (starts in tier) | `116.7f` (**`1.944 s`**) | `0.934 s` | `0.682 s` |
| `5` | **HYPER HEXAGONEST** | `2` / `true` | `51` (`0x33`) | `40.0` | — | `40.0` | `40.0` (starts in tier) | `96.25f` (**`1.604 s`**) | `0.771 s` | `0.562 s` |

Exact travel-time table (from `dist = 4000`, `2000`, and `1500` to player collision `dist = 150`):

| `wall_speed` (raw/f) | `4000 → 150` | `2000 → 150` | `1500 → 150` |
|---:|---:|---:|---:|
| `22` | `175.00 f` (`2.917 s`) | `84.09 f` (`1.402 s`) | `61.36 f` (`1.023 s`) |
| `24` | `160.42 f` (`2.674 s`) | `77.08 f` (`1.285 s`) | `56.25 f` (`0.938 s`) |
| `25` | `154.00 f` (`2.567 s`) | `74.00 f` (`1.233 s`) | `54.00 f` (`0.900 s`) |
| `28` | `137.50 f` (`2.292 s`) | `66.07 f` (`1.101 s`) | `48.21 f` (`0.804 s`) |
| `33` | `116.67 f` (`1.944 s`) | `56.06 f` (`0.934 s`) | `40.91 f` (`0.682 s`) |
| `35` | `110.00 f` (`1.833 s`) | `52.86 f` (`0.881 s`) | `38.57 f` (`0.643 s`) |
| `40` | `96.25 f` (`1.604 s`) | `46.25 f` (`0.771 s`) | `33.75 f` (`0.562 s`) |

---

## 2. Stage Progression, Rotation Modes, Palettes & Morphing (`superhex::gamelogic`)

### Board Rotation Mode (`[game+0x28e8]`) & Camera Tilt

`rotation_mode` values (updated in `gameclass::updatevisualeffects`):
- `0` / `1`: `-1.0°/f` / `+1.0°/f` (`±60°/s`)
- `2` / `3`: `-2.0°/f` / `+2.0°/f` (`±120°/s`)
- `4` / `5`: `-3.0°/f` / `+3.0°/f` (`±180°/s`)
- `6` / `7`: `-4.0°/f` / `+4.0°/f` (`±240°/s`)
- `8+`: bounces within `±30°` at `4.0°/f` (`±240°/s`)

When `gamelogic()` picks a new `rotation_mode` on a wave trigger, it loops `ofRandom(2)` until the new mode differs from the previous mode, and sets the rotation-speed flash timer `[game+0x2910] = 12.0f`.

| Stage(s) | Start `rot_mode` | `wave_index == 5` | `wave_index % 4 == 0 && wave_index > 5` | `otisrotate()` Tilt |
|---|---|---|---|---|
| `0` (`HEXAGON`) | `0..1` (`±1°/f`) | `0..1` (`±1°/f`) | `elapsed ≤ 3600`: `2..3` (`±2°/f`); `elapsed > 3600`: `4..5` (`±3°/f`) | Off (except camera flip event `[game+0x53ec]` at wave `10` & `wave%20==0 && wave>21`) |
| `1` (`HEXAGONER`) | `0..1` (`±1°/f`) | `0..1` (`±1°/f`) | `elapsed ≤ 3600`: `2..3` (`±2°/f`); `elapsed > 3600`: `4..5` (`±3°/f`) | Active (`±10°` / `±20°` at `1°/f`) |
| `2` (`HEXAGONEST`) | `2..3` (`±2°/f`) | `2..3` (`±2°/f`) | `elapsed ≤ 3600`: `4..5` (`±3°/f`); `3600 < elapsed ≤ 7200`: `6..7` (`±4°/f`); `elapsed > 7200`: `8..9` (bounce `±30°`) | Off initially; toggled at `elapsed > 8000` when `wave % 5 == 0` |
| `3` (`HYPER HEXAGON`) | `4..5` (`±3°/f`) | — (starts at `31`) | `4..5` (`±3°/f`) (because `elapsed` has `+3600` offset) | Off initially; flip event on `wave % 20 == 0` |
| `4` (`HYPER HEXAGONER`) | `4..5` (`±3°/f`) | — (starts at `51`) | `4..5` (`±3°/f`) (because `elapsed` has `+3600` offset) | Active (`±20°` at `1°/f`) |
| `5` (`HYPER HEXAGONEST`) | `4..5` (`±3°/f`) | — (starts at `51`) | `6..7` (`±4°/f`) (`3600 < elapsed ≤ 7200`); `8..9` after `60s` real time | Toggled when `wave == 12,24,48` or `elapsed > 8000 && wave%5==0` |

### Mid-Run Palette & Stage Transitions (by effective `elapsed` frames)

| `base_stage` | `0..3600` (`0–60s`) | `3600..7200` (`60–120s`) | `7200..10800` (`120–180s`) | `> 10800` (`>180s`) |
|---|---|---|---|---|
| `0` | pal `0` | pal `3` (Hyper Hexagon) | pal `1` | `changetostage(1)` → Hyper Hexagoner (`pal=6`, `spd=33`, `wave=51`) |
| `1` | pal `5` | pal `6` (Hyper Hexagoner) | pal `7` (inverted) | `changetostage(0)` → Hyper Hexagonest (`pal=9`, `spd=40`, `pspd=9`, `wave=51`) |
| `2` | cycles `10..15` every `120f` (`2.0s`) | pal `9` (Hyper Hexagonest) | pal `30` (white/black) | *(beating `60s` on Hyper Hexagonest triggers `secretending()`)* |

---

## 3. Exact Wave-Selection Logic (`superhex::gamelogic()`)

Note on `ofRandom(N)`: returns a float uniformly in `[0, N)`, truncated via `cvttss2si` to integer **`0 .. N-1`**. So `int(ofRandom(100)) <= K` triggers with probability `(K + 1) / 100` (e.g., `<= 10` is **11%**, `<= 20` is **21%**, `<= 30` is **31%**, `<= 40` is **41%**, `<= 50` is **51%**, `> 60` is **39%**, `<= 80` is **81%**).

Every time `wait_flag == 0` and `wave_timer <= 0`, `wave_timer` is reset to `0`, `wall_speed` and `rot_mode` update, a wave is chosen (below), and then `wave_index++` (`[game+0x28b8]`).

### Stage 0 (`HEXAGON`) & Stage 3 (`HYPER HEXAGON`)

- **`wave_index == 0`**: normal → **`90`**; `hyper_intro > 0` → **`93`**.
- **If `hyper_intro > 0`** (Stage 3 first tick, `wave_index == 31`): spawns **`93`**, clears `hyper_intro = 0`, skips rest.
- **`wave_index == 10` or (`wave_index % 20 == 0 && wave_index > 21`)**: sets `wave_timer = 5.0` frames (unscaled), sets `[game+0x53ec] = 1 + int(ofRandom(2))` (camera flip/tilt), increments `wave_index`, **no wall wave spawned**.
- **`wave_index > 0 && wave_index % 4 == 0 && sides == 6 && morph_state == 0`**: spawns **`101`**.
- **`wave_index <= 5`**: spawns **`200`**.
- **`6 <= wave_index <= 11`**: sets `side_morph_timer = 5.0f` (`[game+0x164]`), then:
  - `11%` (`rand(100) <= 10`): `rand(3)` → `0`: **`103`**, `1`: **`107`**, `2`: `wall_speed < 26.0 ?` **`105`** `:` **`108`**.
  - `89%`: **`200`**.
- **`wave_index >= 12`** *(Stage 0 & Stage 3 **only** — this is how `sides` morphs `6 ↔ 5 ↔ 4`!)*:
  - `side_morph_timer += expectedFrameDelta` (`[game+0x164]`).
  - **If `side_morph_timer >= 4.0f`**: resets `side_morph_timer = 0.0f` and spawns a morph wave based on current `sides`:
    - `sides == 6`: `51%` (`<= 50`) → **`401`** (6→5); `49%` → **`400`** (6→5).
    - `sides == 5`: `51%` (`<= 50`) → **`407`** (5→6); `49%` → (`51%` **`403`**, `49%` **`402`**, both 5→4).
    - `sides == 4`: **`406`** (4→5).
    - `sides == 3`: **`405`** *(no-op stub in original binary)*.
  - **Else (`side_morph_timer < 4.0f`)**: let `eff_sides = (morph_state == 1 ? sides - 1 : sides)`:
    - `eff_sides == 6`:
      - `31%` (`rand(100) <= 30`): `rand(3)` →
        - `0`: **`103`**
        - `1`: **`107`**
        - `2`: if `wall_speed < 26.0` → **`105`**; else if `elapsed > 3600.0 && rand(100) <= 50` → (`51%` **`120`**, `49%` **`121`**); else **`108`**.
      - `69%`: **`202`**.
    - `eff_sides == 5`: `81%` (`<= 80`) **`300`**, `19%` **`500`**.
    - `eff_sides == 4`: `81%` (`<= 80`) **`301`**, `19%` **`501`**.
    - `eff_sides == 3`: `81%` (`<= 80`) **`302`**, `19%` **`502`**.

> **Important quirk**: Because `wave_index == 11` sets `side_morph_timer = 5.0f`, on `wave_index == 12` it becomes `6.0 >= 4.0` and **immediately** triggers the first `6 → 5` morph wave (`400`/`401`), then resets to `0` and triggers a morph every **4 waves** thereafter.
>
> **Hyper Hexagon** starts at `wave_index = 31` with `side_morph_timer = 0.0f` and `elapsed = 3600+`, so `120`/`121` are unlocked immediately, and it first morphs after 4 non-intro waves (`32, 33, 34, 35`).

#### Morph State Machine (`[game+0x158]`, `updatevisualeffects`)

- `lane == 20` arrives (`dist <= 0`) → `morph_state = 1`, `wait_flag = 0` → sets `[game+0x5408] = 20.0f`, increments `morph_t` by `+0.1/frame` (`10` frames = `0.167 s`) to `1.0`, then `sides--`, `morph_t = 0`, `morph_state = 0`.
- `lane == 21` arrives (`dist <= 0`) → `morph_state = 2`, `wait_flag = 0` → if `sides <= 5`, increments `sides++`, sets `morph_t = 1.0`, transitions to state `3` → decrements `morph_t` by `-0.1/frame` (`10` frames = `0.167 s`) to `0.0`, then `morph_state = 0`.
- Returning to menu / death while `sides <= 5` triggers state `4 → 5` (same as `2 → 3` without setting `[game+0x5408]`).

### Stage 1 (`HEXAGONER`) & Stage 4 (`HYPER HEXAGONER`) — Always 6-Sided

- **`wave_index == 0`**: normal → **`91`**; `hyper_intro > 0` → **`94`**.
- **If `hyper_intro > 0`** (Stage 4 first tick, `wave_index == 51`): spawns **`94`**, clears `hyper_intro = 0`, skips rest.
- **`wave_index % 20 == 0 && wave_index > 0`**: sets `[game+0x53e0] = 1` (pull-back pulse), picks `rand(4)`:
  - `0`: **`101`**, `1`: **`103`**, `2`: **`108`**, `3`: `51%` **`112`** / `49%` **`113`**.
- **`wave_index % 4 == 0 && wave_index > 0`**: **`101`**.
- **`wave_index <= 5`**:
  - `wave_index == 1`: `rand(5)` → `0`: **`101`**, `1`: **`103`**, `2`: **`104`**, `3`: **`111`**, `4`: `51%` **`112`** / `49%` **`113`**.
  - `wave_index in {2, 3, 5}`: **`200`**.
- **`6 <= wave_index <= 11`**:
  - `21%` (`rand(100) <= 20`): same `rand(5)` pool `{101, 103, 104, 111, 112/113}`.
  - `79%`: **`200`**.
- **`12 <= wave_index <= 24`**:
  - `31%` (`rand(100) <= 30`): `rand(4)` → `0`: **`101`**, `1`: **`103`**, `2`: **`104`**, `3`: **`108`**.
  - `69%`: `51%` **`200`** / `49%` **`201`**.
- **`25 <= wave_index <= 49`**:
  - `41%` (`rand(100) <= 40`): `rand(4)` → `0`: **`101`**, `1`: **`102`**, `2`: **`104`**, `3`: **`108`**.
  - `59%`: **`201`**.
- **`wave_index > 49`** *(includes all of **Hyper Hexagoner**)*:
  - `39%` (`rand(100) > 60`): `51%` **`201`** / `49%` **`202`**.
  - `61%`: `n = (elapsed > 3600.0 ? 6 : 5)`, `r = rand(n)`:
    - `0`: **`101`**, `1`: **`102`**, `2`: **`107`**, `3`: **`108`**, `4`: `51%` **`109`** / `49%` **`110`**, `5`: `51%` **`103`** / `49%` **`123`**.

### Stage 2 (`HEXAGONEST`) & Stage 5 (`HYPER HEXAGONEST`) — Always 6-Sided

- **`wave_index == 0`**: normal → **`92`**; `hyper_intro > 0` → **`95`**.
- **If `hyper_intro > 0`** (Stage 5 first tick, `wave_index == 51`): spawns **`95`**, clears `hyper_intro = 0`, skips rest.
- **Tilt pulse trigger**: if `wave_index in {12, 24, 48}` OR (`elapsed > 8000.0 && wave_index % 5 == 0`), sets `[game+0x53f8] = 1`.
- **`wave_index % 20 == 0 && wave_index > 0`**: sets `[game+0x53e0] = 1` (pull-back pulse), picks `rand(4)`:
  - `0`: **`101`**, `1`: **`102`**, `2`: **`104`**, `3`: **`108`**.
- **`wave_index % 4 == 0 && wave_index > 0`**: **`101`**.
- **`wave_index <= 5`**: **`200`**.
- **`6 <= wave_index <= 11`**:
  - `21%` (`rand(100) <= 20`): `rand(4)` → `0`: **`101`**, `1`: **`102`**, `2`: **`104`**, `3`: **`108`**.
  - `79%`: **`200`**.
- **`12 <= wave_index <= 24`**:
  - `31%` (`rand(100) <= 30`): `rand(5)` → `0`: **`101`**, `1`: **`102`**, `2`: **`104`**, `3`: **`108`**, `4`: `51%` **`110`** / `49%` **`109`**.
  - `69%`: `51%` **`200`** / `49%` **`201`**.
- **`25 <= wave_index <= 49`**:
  - `41%` (`rand(100) <= 40`): `rand(4)` → `0`: **`101`**, `1`: **`102`**, `2`: **`108`**, `3`: `51%` **`110`** / `49%` **`109`**.
  - `59%`: **`201`**.
- **`wave_index > 49`** *(includes all of **Hyper Hexagonest**)*:
  - `39%` (`rand(100) > 60`): `51%` **`201`** / `49%` **`202`**.
  - `61%`:
    - `elapsed <= 3600.0`: `r = rand(3)` (`0..2`)
    - `3600.0 < elapsed <= 7200.0`: `r = rand(4)` (`0..3`) *(Hyper Hexagonest 0–60s)*
    - `elapsed > 7200.0`: `r = rand(7)` (`0..6`)
    - `0`: **`101`**, `1`: **`102`**, `2`: `51%` **`110`** / `49%` **`109`**, `3`: **`125`**, `4`: `51%` **`113`** / `49%` **`112`**, `5`: `51%` **`600`** / `49%` **`120`**, `6`: `51%` **`103`** / `49%` **`123`**.

*(Note: wave `205` is only used in `secretending()`, and wave `1000` is the ending/credits wall curtain; wave `1001` is a full 6-wall ring in `secretending()`.)*

---

## 4. Exact Wave Definitions (`gameclass::generatewave(int)`)

Every tuple is `(lane, dist_offset_raw, thickness_raw)` where actual spawn distance is **`4000 + dist_offset_raw`**. `type` is always `0`.
`raw_timer` is the wave timer at reference speed `wall_speed = 20.0`; actual timer in frames is **`(raw_timer * 20.0) / wall_speed`**.
Unless noted as a branching wave, `ROT6` means the entire non-sentinel pattern rotates by `+r mod 6` for `r = int(ofRandom(6))`.

### Intro Waves (`90..95`)

Each intro wave spawns 3 rings separated by `1000` raw units (`thickness = 200`, `raw_timer = 200.0`):
- Ring 0 (`d = d0`): 2 opposite walls `(r0, d0, 200), ((r0+3)%6, d0, 200)` with `r0 = rand(6)`.
- Ring 1 (`d = d0 + 1000`): 3 alternating walls `(r1, d1, 200), ((r1+2)%6, d1, 200), ((r1+4)%6, d1, 200)` with `r1 = rand(6)`.
- Ring 2 (`d = d0 + 2000`): same 11-entry random ring table as **Wave `200`** (`r2 = rand(11)`).

| Wave | Stage | `d0` | `d1` | `d2` | `raw_timer` |
|---:|---|---:|---:|---:|---:|
| `90` | Stage 0 normal | `-700` | `+300` | `+1300` | `200.0` |
| `91` | Stage 1 normal | `-565` | `+435` | `+1435` | `200.0` |
| `92` | Stage 2 normal | `+50` | `+1050` | `+2050` | `200.0` |
| `93` | Stage 3 hyper intro | `-50` | `+950` | `+1950` | `200.0` |
| `94` | Stage 4 hyper intro | `-50` | `+950` | `+1950` | `200.0` |
| `95` | Stage 5 hyper intro | `+375` | `+1375` | `+2375` | `200.0` |

### Core 6-Sided Pattern Waves (`101..125`, `600`) — All `ROT6`

| Wave | Description | `raw_timer` | Flags | Exact `(lane, dist_offset, thickness)` (base `r = 0`) |
|---:|---|---:|---|---|
| **`101`** | C-wall ×3 (5-wall alternating opposite gaps, gap/thick = `1000/200 = 5.0`) | `200.0` | — | `(0,0,200),(1,0,200),(2,0,200),(4,0,200),(5,0,200), (3,1200,200),(4,1200,200),(5,1200,200),(1,1200,200),(2,1200,200), (0,2400,200),(1,2400,200),(2,2400,200),(4,2400,200),(5,2400,200)` |
| **`102`** | Alternating 3-wall rings ×5 + 2-wall cap (gap/thick = `400/200 = 2.0`) | `220.0` | — | `(0,0,200),(2,0,200),(4,0,200), (1,600,200),(3,600,200),(5,600,200), (0,1200,200),(2,1200,200),(4,1200,200), (1,1800,200),(3,1800,200),(5,1800,200), (0,2400,200),(2,2400,200),(4,2400,200), (1,3200,400),(4,3200,400)` |
| **`103`** | Double corridor zig-zag | `240.0` | `lane=22` pull-back | `(22,-1000,1), (0,0,3520),(3,0,3520), (1,0,300),(2,800,300),(1,1600,300),(2,2400,300),(1,3200,300), (4,0,300),(5,800,300),(4,1600,300),(5,2400,300),(4,3200,300)` |
| **`104`** | C-wall switchback ×3 (gap/thick = `1200/200 = 6.0`) | `240.0` | `lane=22` pull-back | `(22,-1000,1), (1,0,200),(2,0,200),(3,0,200),(4,0,200),(5,0,3010), (0,1400,200),(1,1400,200),(2,1400,200),(3,1400,200), (4,2800,200),(3,2800,200),(2,2800,200),(1,2800,200)` |
| **`105`** | 6-side spiral staircase (step `200`, thick `300`) | `300.0` | — | `(1,0,200),(2,0,400),(3,0,600),(4,0,800),(5,0,1000), (0,800,300),(1,1000,300),(2,1200,300),(3,1400,300),(4,1600,300),(5,1800,300),(0,2000,300), (1,2200,1100),(2,2400,900),(3,2600,700),(4,2800,500),(5,3000,300)` |
| **`107`** | Symmetrical funnel | `200.0` | — | `(1,0,200),(2,0,800),(3,0,1400),(4,0,800),(5,0,200), (0,1000,1800), (1,1400,1600),(5,1400,1600), (2,2000,800),(4,2000,800)` |
| **`108`** | 5-wall gate + central funnel | `200.0` | — | `(1,0,200),(2,0,200),(3,0,200),(4,0,200),(5,0,200), (0,800,2400),(1,800,600),(2,1000,400),(4,1000,400),(5,800,600), (2,2000,400),(3,1800,1000),(4,2000,400), (1,2800,400),(5,2800,400)` |
| **`109`** | Dual-helix CW (step `300`, thick `300`) | `180.0` | — | `(1,0,300),(2,0,600),(4,0,300),(5,0,600), (0,600,300),(3,600,300), (1,900,300),(4,900,300), (2,1200,300),(5,1200,300), (3,1500,300),(0,1500,300), (4,1800,300),(1,1800,300), (5,2100,600),(2,2100,600), (0,2400,300),(3,2400,300)` |
| **`110`** | Dual-helix CCW (mirror of `109`) | `180.0` | — | `(5,0,300),(4,0,600),(2,0,300),(1,0,600), (0,600,300),(3,600,300), (5,900,300),(2,900,300), (4,1200,300),(1,1200,300), (3,1500,300),(0,1500,300), (2,1800,300),(5,1800,300), (1,2100,600),(4,2100,600), (0,2400,300),(3,2400,300)` |
| **`111`** | Double C-wall bounce corridor ×6 | `200.0` | `lane=22` pull-back | `(22,-1000,1), (4,0,3200), (5,0,200),(0,0,200),(1,0,200), (1,600,200),(2,600,200),(3,600,200), (5,1200,200),(0,1200,200),(1,1200,200), (1,1800,200),(2,1800,200),(3,1800,200), (5,2400,200),(0,2400,200),(1,2400,200), (1,3000,200),(2,3000,200),(3,3000,200)` |
| **`112`** | 5-wall spiral CW ×6 (gap/thick = `400/200 = 2.0`) | `200.0` | `lane=22` pull-back | `(22,-1000,1),` then for `k=0..5` at `d=600*k`: 5 walls skipping lane `k % 6` (thickness `200`) |
| **`113`** | 5-wall spiral CCW ×6 (mirror of `112`) | `200.0` | `lane=22` pull-back | `(22,-1000,1),` then for `k=0..5` at `d=600*k`: 5 walls skipping lane `(6 - k) % 6` (thickness `200`) |
| **`120`** | 4-wall shift A ×6 (2-lane gaps: `{0,3},{2,5},{1,4}` ×2) | `200.0` | — | `k=0..5` at `d=600*k`, `thick=200`, open lanes: `k=0:(0,3), 1:(2,5), 2:(1,4), 3:(0,3), 4:(2,5), 5:(1,4)` |
| **`121`** | 4-wall shift B ×6 (2-lane gaps: `{0,3},{1,4},{2,5}` ×2) | `200.0` | — | `k=0..5` at `d=600*k`, `thick=200`, open lanes: `k=0:(0,3), 1:(1,4), 2:(2,5), 3:(0,3), 4:(1,4), 5:(2,5)` |
| **`123`** | Long zig-zag tunnel ×5 | `350.0` | — | `(0,0,5400),(5,0,5400), (1,0,200),(2,0,200),(3,0,200), (2,1200,200),(3,1200,400),(4,1200,600), (1,2400,600),(2,2400,400),(3,2400,200), (2,3600,200),(3,3600,400),(4,3600,600), (1,4800,600),(2,4800,400),(3,4800,200)` |
| **`125`** | 4-wall rapid shift ×6 | `220.0` | — | `k=0..5` at `d=600*k`, `thick=200`, open lanes: `k=0:(0,3), 1:(2,5), 2:(1,4), 3:(2,5), 4:(0,3), 5:(1,4)` |
| **`600`** | Alternating thick 3-wall ring ×2 (fixed) | `120.0` | No rand | `(0,0,400),(2,0,400),(4,0,400), (0,1200,400),(2,1200,400),(4,1200,400)` |

### Random Filler / Mini Waves (`200..205`)

- **Wave `200`** (`raw_timer = 60.0`, `r = int(ofRandom(11))`):
  - `r = 0..3`: `(0,0,200),(2,0,200),(4,0,200)` (36.4%)
  - `r = 4..6`: `(1,0,200),(3,0,200),(5,0,200)` (27.3%)
  - `r = 7`: `(0,0,200),(1,0,200),(2,0,200),(4,0,200)` (9.1%)
  - `r = 8`: `(1,0,200),(3,0,200),(4,0,200),(5,0,200)` (9.1%)
  - `r = 9`: `(1,0,200),(2,0,200),(3,0,200),(4,0,200),(5,0,200)` (9.1%)
  - `r = 10`: `(0,0,200),(1,0,200),(2,0,200),(4,0,200),(5,0,200)` (9.1%)
- **Wave `201`** (`raw_timer = 60.0`, `ROT6`): `(0,0,400),(2,0,400),(4,0,400)`.
- **Wave `202`** (`r0 = int(ofRandom(4))`, then `ROT6` via `r1 = int(ofRandom(6))`):
  - `r0 = 0` (`raw_timer = 70.0`): `(0,0,200),(0,400,200),(3,0,200),(3,400,200)`
  - `r0 = 1` (`raw_timer = 60.0`): `(1,0,200),(2,0,200),(3,0,200),(4,0,200),(5,0,200)`
  - `r0 = 2` (`raw_timer = 60.0`): `(0,0,200),(2,0,200),(4,0,200),(0,400,200),(2,400,200),(4,400,200)`
  - `r0 = 3` (`raw_timer = 60.0`): `(0,0,200),(1,0,200),(2,0,200),(4,0,200)`
- **Wave `205`** (`secretending` only, `r0 = int(ofRandom(2))`, then `ROT6`):
  - `r0 = 0` (`raw_timer = 60.0`): `(0,0,200),(3,0,200)`
  - `r0 = 1` (`raw_timer = 60.0`): `(0,0,200),(1,0,200),(2,0,200)`

### 5-, 4-, & 3-Sided Waves (`300..302`, `500..502`)

- **Wave `300`** (5-sided, `r0 = rand(5)`, then rotate `+r1 mod 5`):
  - `r0 = 0` (`t = 70`): `(0,0,200),(0,400,200),(3,0,200),(3,400,200)`
  - `r0 = 1` (`t = 60`): `(1,0,200),(2,0,200),(3,0,200),(4,0,200)`
  - `r0 = 2` (`t = 60`): `(0,0,200),(2,0,200),(4,0,200),(0,400,200),(2,400,200),(4,400,200)`
  - `r0 = 3` (`t = 60`): `(0,0,200),(1,0,200),(2,0,200),(4,0,200)`
  - `r0 = 4` (`t = 160`): `(0,0,200),(1,0,200),(2,0,200),(4,0,200), (1,1000,200),(2,1000,200),(3,1000,200),(4,1000,200), (0,2000,200),(1,2000,200),(2,2000,200),(4,2000,200)`
- **Wave `301`** (4-sided, `r0 = rand(5)`, then rotate `+r1 mod 4`):
  - `r0 = 0` (`t = 70`): `(0,0,200),(0,400,200),(2,0,200),(2,400,200)`
  - `r0 = 1` (`t = 85`): `(0,0,200),(2,600,200),(1,0,200),(3,0,200)`
  - `r0 = 2` (`t = 85`): `(0,0,200),(1,0,200),(2,0,200),(1,600,200),(2,600,200),(3,600,200)`
  - `r0 = 3` (`t = 60`): `(0,0,200),(1,0,200),(2,0,200)`
  - `r0 = 4` (`t = 250`): `(0,0,200),(1,0,200),(2,0,200), (0,1000,200),(2,1000,200),(3,1000,200), (0,2000,200),(1,2000,200),(2,2000,200), (0,3000,200),(2,3000,200),(3,3000,200), (0,4000,200),(1,4000,200),(2,4000,200)`
- **Wave `302`** (3-sided, `r0 = rand(4)`, then rotate `+r1 mod 3`):
  - `r0 = 0` (`t = 70`): `(0,0,200),(0,400,200),(2,0,200),(2,400,200)`
  - `r0 = 1` (`t = 85`): `(0,0,200),(2,600,200),(1,0,200)`
  - `r0 = 2` (`t = 85`): `(0,0,200),(1,0,200),(1,600,200),(2,600,200)`
  - `r0 = 3` (`t = 60`): `(0,0,200),(1,0,200)`
- **Wave `500`** (5-sided, `raw_timer = 120.0`, rotate `+rand(5) mod 5`):
  `(0,0,400),(1,0,800),(2,0,400), (3,1000,400),(4,1000,400), (2,1200,400),(0,1200,400)`
- **Wave `501`** (4-sided, `raw_timer = 160.0`, `dir = rand(100) <= 50`, rotate `+rand(4) mod 4`):
  - `dir == true` (51%): `(0,0,200),(3,0,800),(2,0,800),(1,600,1400),(0,1200,800),(3,1800,200)`
  - `dir == false` (49%): `(0,0,200),(1,0,800),(2,0,800),(3,600,1400),(0,1200,800),(1,1800,200)`
- **Wave `502`** (3-sided, `raw_timer = 300.0`, rotate `+rand(3) mod 3`):
  `(0,0,3200),(1,0,200),(2,600,200),(1,1200,200),(2,1800,200),(1,2400,200),(2,3000,200)`

### Morph Transition Waves (`400..407`) — Fixed, No Rotation

All morph waves (except no-op `405`) set **`raw_timer = 5.0`** and **`wait_flag = 1`** (`[game+0x5464] = 1`), pausing wave spawning until the sentinel (`lane=20` or `lane=21`) reaches `dist <= 0`.

| Wave | Transition | Sentinel | Guard Walls |
|---:|---|---|---|
| **`400`** | `6 → 5` | `(20, 0, 1)` | `(0,800,200),(1,800,200),(2,800,200),(4,800,200)` |
| **`401`** | `6 → 5` | `(20, 0, 1)` | `(0,800,200),(2,800,200),(3,800,200),(4,800,200)` |
| **`402`** | `5 → 4` | `(20, 0, 1)` | `(0,800,200),(1,800,200),(2,800,200),(4,800,200)` |
| **`403`** | `5 → 4` | `(20, 0, 1)` | `(0,800,200),(1,800,200),(2,800,200),(4,800,200)` |
| **`405`** | `3` (stub) | — | *No-op: missing switch case in binary; falls through to epilogue leaving `wave_timer = 0`.* |
| **`406`** | `4 → 5` | `(21, 0, 1)` | 3 rings at `d = 800, 1200, 1600`: lanes `0,1,2,3` (`thick = 200`) |
| **`407`** | `5 → 6` | `(21, 0, 1)` | 3 rings at `d = 800, 1200, 1600`: lanes `0,1,2,3,4` (`thick = 200`) |

### Special / Ending Waves (`1000..1001`)

- **Wave `1000`** (`raw_timer = 1200.0`, no rand): `(0..5, 0, 5000)` — full solid tunnel curtain.
- **Wave `1001`** (`raw_timer = 50.0`, no rand): `(0..5, 0, 200)` — full 6-wall ring.

---

## 5. Exact Player Movement & Collision Timing (`superhex::gamelogic()`, `0x470feb`–`0x47136f`)

### Collision Rule (Leading-Edge Hit vs Side-Bounce)

```c
int sector_deg = 360 / sides;
int player_lane = player_angle / sector_deg;

for (each active enemy) {
    if (enemy.lane == player_lane && enemy.dist <= 150) {
        if ((float)enemy.dist < 145.0f - wall_speed) {
            // Player entered the wall laterally AFTER its leading edge passed.
            // If thickness >= 200 (cmp > 199), bounce back to prev_player_angle instead of dying!
            if (enemy.thickness > 199) {
                player_angle = prev_player_angle;
                player_lane = player_angle / sector_deg;
                // Re-checks earlier active enemies [0..i-1] in reverted lane for fatal leading-edge hit
            }
        } else {
            // Fatal hit: 145 - wall_speed <= enemy.dist <= 150
            hit_flag = 1.0f;
        }
    }
}
```

### Player Side-Travel Time (at 60 fps)

| Polygon | Sector Angle | Stages `0,1,3,4` (`7°/f` = `420°/s`) | Stages `2,5` (`9°/f` = `540°/s`) |
|---:|---:|---:|---:|
| `6`-sided (Hexagon) | `60°` | `8.57 f` (**`0.143 s`**) | `6.67 f` (**`0.111 s`**) |
| `5`-sided (Pentagon) | `72°` | `10.29 f` (**`0.171 s`**) | `8.00 f` (**`0.133 s`**) |
| `4`-sided (Square) | `90°` | `12.86 f` (**`0.214 s`**) | `10.00 f` (**`0.167 s`**) |
| `3`-sided (Triangle) | `120°` | `17.14 f` (**`0.286 s`**) | `13.33 f` (**`0.222 s`**) |

### Consecutive-Wall Timing on Stage 0 (`HEXAGON`) & Higher Speeds

*(Ring-to-ring period = `ring_step / wall_speed / 60`; wave duration = `(raw_timer * 20 / wall_speed) / 60`.)*

| Wave | Pattern | `raw_timer` | Ring Step (`raw`) | Gap/Thick Ratio | `@ spd=22` (Hexagon start) | `@ spd=28` (Hexagon w30+) | `@ spd=33` (Hyper / 60s+) | `@ spd=40` (Hyperest) |
|---:|---|---:|---:|---:|---|---|---|---|
| `101` | C-wall ×3 | `200` | `1200` | `1000/200 = 5.0` | step **`0.909 s`**, dur `3.030 s` | step **`0.714 s`**, dur `2.381 s` | step **`0.606 s`**, dur `2.020 s` | step **`0.500 s`**, dur `1.667 s` |
| `102` | Alt 3-wall rings ×5 | `220` | `600` | `400/200 = 2.0` | step **`0.455 s`**, dur `3.333 s` | step **`0.357 s`**, dur `2.619 s` | step **`0.303 s`**, dur `2.222 s` | step **`0.250 s`**, dur `1.833 s` |
| `103` | Double corridor | `240` | `800` | `500/300 = 1.67` | step **`0.606 s`**, dur `3.636 s` | step **`0.476 s`**, dur `2.857 s` | step **`0.404 s`**, dur `2.424 s` | step **`0.333 s`**, dur `2.000 s` |
| `104` | C-wall switchback ×3 | `240` | `1400` | `1200/200 = 6.0` | step **`1.061 s`**, dur `3.636 s` | step **`0.833 s`**, dur `2.857 s` | step **`0.707 s`**, dur `2.424 s` | step **`0.583 s`**, dur `2.000 s` |
| `105` | 6-side spiral staircase | `300` | `200` (stair) | *(overlap)* | step **`0.152 s`**, dur `4.545 s` | step **`0.119 s`**, dur `3.571 s` | step **`0.101 s`**, dur `3.030 s` | step **`0.083 s`**, dur `2.500 s` |
| `107` | Symmetrical funnel | `200` | `400..1000` | varies | dur `3.030 s` | dur `2.381 s` | dur `2.020 s` | dur `1.667 s` |
| `108` | 5-wall gate + funnel | `200` | `800..1000` | varies | step **`0.606 s`**, dur `3.030 s` | step **`0.476 s`**, dur `2.381 s` | step **`0.404 s`**, dur `2.020 s` | step **`0.333 s`**, dur `1.667 s` |
| `109`/`110` | Dual-helix CW/CCW | `180` | `300` | `0/300` (touching) | step **`0.227 s`**, dur `2.727 s` | step **`0.179 s`**, dur `2.143 s` | step **`0.152 s`**, dur `1.818 s` | step **`0.125 s`**, dur `1.500 s` |
| `112`/`113` | 5-wall spiral CW/CCW | `200` | `600` | `400/200 = 2.0` | step **`0.455 s`**, dur `3.030 s` | step **`0.357 s`**, dur `2.381 s` | step **`0.303 s`**, dur `2.020 s` | step **`0.250 s`**, dur `1.667 s` |
| `120`/`121` | 4-wall shift ×6 | `200` | `600` | `400/200 = 2.0` | step **`0.455 s`**, dur `3.030 s` | step **`0.357 s`**, dur `2.381 s` | step **`0.303 s`**, dur `2.020 s` | step **`0.250 s`**, dur `1.667 s` |
| `123` | Long zig-zag tunnel | `350` | `1200` | varies | step **`0.909 s`**, dur `5.303 s` | step **`0.714 s`**, dur `4.167 s` | step **`0.606 s`**, dur `3.535 s` | step **`0.500 s`**, dur `2.917 s` |
| `125` | 4-wall rapid shift ×6 | `220` | `600` | `400/200 = 2.0` | step **`0.455 s`**, dur `3.333 s` | step **`0.357 s`**, dur `2.619 s` | step **`0.303 s`**, dur `2.222 s` | step **`0.250 s`**, dur `1.833 s` |
| `200`/`201` | Single filler ring | `60` | — | — | dur **`0.909 s`** | dur **`0.714 s`** | dur **`0.606 s`** | dur **`0.500 s`** |
| `202` | Mini 2-ring (`r0=0`) | `70` | `400` | `200/200 = 1.0` | step **`0.303 s`**, dur `1.061 s` | step **`0.238 s`**, dur `0.833 s` | step **`0.202 s`**, dur `0.707 s` | step **`0.167 s`**, dur `0.583 s` |
| `600` | Alt thick ring ×2 | `120` | `1200` | `800/400 = 2.0` | step **`0.909 s`**, dur `1.818 s` | step **`0.714 s`**, dur `1.429 s` | step **`0.606 s`**, dur `1.212 s` | step **`0.500 s`**, dur `1.000 s` |
