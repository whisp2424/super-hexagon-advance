# AGENTS.md

Super Hexagon Advance: GBA port of Super Hexagon targeting 16.78 MHz ARM7TDMI, Mode 4 (240x160, 8bpp page-flipped), 60 Hz fixed step (280,896 cycles/frame), 32 MiB ROM budget.

## Commands

- Extract assets from a legal copy's `data/` folder only (no game binary required):
  `SUPER_HEXAGON_DIR="/path/to/Super Hexagon/data" make assets`
- Build and patch header (ARM toolchain must exist under `.tools/sysroot/usr/bin/`): `make`
- Validate header and ROM/audio budgets (expect 7/7 pass, 0 warnings, checksum `0x36`): `make check`
- Headless test runner (compile once if missing):
  `gcc -O2 -Wall -Wextra -o tools/libretro_runner tools/libretro_runner.c -ldl -lm`
  Run with `--rom build/super_hexagon.gba --frames N --input <frame>:<buttons>[:<dur>] --shot <frame>:<file.ppm> --audio-stats --save-dir <dir>` (auto-detects `.tools/sysroot/usr/lib64/libretro/mgba_libretro.so`).
- Convert PPM shots to PNG or contact sheet: `python3 tools/ppm_to_png.py <in.ppm> <out.png> --scale 3` (or `--sheet out.png --cols auto`).

## Hard constraints

- Keep generated and proprietary files out of git: `assets/extracted/`, `build/`, `.tools/`, `shots/`, `*.gba`, `*.pcm`, `*.ogg`, `*.dat`, `*.srm`, `*.sav`, `gba_bios.bin`.
- Preserve `data/`-only extraction in `tools/extract_assets.py` and `tools/extract_logo.py` (`music/music1..4.dat`, `sounds/*.ogg`, `fonts/bumpitup.ttf`). Beat envelopes are derived from audio, not the PC executable.
- Leave `src/raster.c`, `src/audio.c`, and `src/span_arm.s` compiled as ARM `-O3` in IWRAM; keep non-hot C in Thumb `-O2`.
- Keep framebuffer clears interruptible (`fill_words_arm` in `src/span_arm.s`). Blocking `dma3_fill32` stalls the VBlank audio IRQ and causes crackles.
- `tools/fix_rom.py` embeds the standard 156-byte GBA boot logo and updates the complement checksum at `0xBD`. Always build through `make` so `fix_rom.py` runs.
- Menus (Title, Stage Select, Options, Credits, High Scores) play no background music. Confirming a locked stage is silent.
- Do not re-add `SELECT` mute or `100% SAVE` in Options. The 100% unlock shortcut is `SELECT + L + R` on Title or Stage Select.

## Audio and hardware facts

- Dual DirectSound stereo: FIFO A drives Left, FIFO B drives Right at 26,757.92 Hz (`Timer 0` reload `-627`, exact 448 samples/frame = 28 x 16B bursts).
- 4-frame ring buffers phase-locked to VBlank via `audio_start_timer_synced()`.
- `music1..4` are planar signed 8-bit stereo PCM with 2nd-order noise shaping. `music5` (Secret Ending) streams `music3` backwards after 78 silent lead-in frames and never loops.
- 16 mono SFX clips mix up to 2 voices in ARM IWRAM (`mix_sfx2_arm`) with saturation.
- Save format: 32 KB SRAM, magic `SHX3` (`src/sram.c`). Write only on meaningful state changes (best, unlock, settings, delete records).
- Reference ROM budget: 31,251,600 B (93.14% of 32 MiB); audio is 31,138,090 B (92.80%); free is 2,302,832 B (6.86%).

## Gameplay invariants

- Exact raw wall units in `src/waves.c`: spawn `4000`, standard thickness `200`, speed `22..40`, collision `145 - wall_speed <= dist <= 150`.
- Collision pass checks all active walls before advancing wall distances. Movement uses Last-Input-Priority SOCD for `LEFT`/`RIGHT`, `L`/`R`, and `B`/`A`.
- On 6↔5↔4 morphs, `morph_cooldown = 20` freezes walls and pauses wave spawning so morphs cannot produce unfair deaths.
- 60s Hyper transitions (stages 0..4) crossfade smoothly. 180s stage escalations flash 5 frames, call `waves_escalate_to_hyper()` (clears all walls, resets morph/spinburst, sets `wave_index = 51`, `hyper_intro = 1`), snap palette (`6` or `9`), and layer `SFX_AWESOME` + `SFX_START`.
- Void entries (120s Hyper Hexagonest or ending) snap `pal_set(30, true)` and lock `s_world_angle_q8 = 43 << 8`.
- `lane == 22` sentinel triggers zoom pulse (`s_zoom_state = 1`), not spinburst.
- Stage Select rotates CCW (`-6°/f`) on `RIGHT` and CW (`+6°/f`) on `LEFT`. Locked text uses hardware OAM sprites to stay under frame budget.
- `PAL 9` (Hyper Hexagonest) uses standard `COL_WALL` borders and dark button text via `pal_uses_dark_btn_text()`.

## Reverse-engineering specs

Open these only when touching the matching subsystem:

- `docs/game-spec.md`: palettes (`PAL 0..15, 30, 100, 101`), stage configs, difficulty labels, rank thresholds, base audio mapping.
- `docs/levels-spec.md`: wave IDs, per-stage wave pools, speed ramps, sentinel lanes, rotation mode table.
- `docs/morph-hud-exact-spec.md`: `side_shrink` morph state machine, collision timing, stepped `TIME`/`BEST` HUD and progress bar.
- `docs/ui-audio-exact-spec.md`: every `play`/`playef` callsite, death flash/shockwave sequence, Game Over layout, locked `PAL 100` screen. (Supersedes `docs/polish-spec.md` where they conflict.)
- `docs/ending-credits-select-spec.md`: Secret Ending phase timeline, 4-page Credits layout, Stage Select 3D tilt and spin math.
- `docs/polish-spec.md`: arcade/local leaderboard default entries referenced by `src/sram.c`.
