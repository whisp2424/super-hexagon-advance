#ifndef GAME_H
#define GAME_H

#include "gba.h"
#include "sram.h"

/* Game states */
typedef enum {
    STATE_TITLE = 0,
    STATE_SELECT,
    STATE_PLAYING,
    STATE_DYING,
    STATE_GAMEOVER,
    STATE_WIN,
    STATE_ENDING
} GameState;

/* Stage IDs */
typedef enum {
    STAGE_HEXAGON = 0,
    STAGE_HEXAGONER,
    STAGE_HEXAGONEST,
    STAGE_HYPER_HEXAGON,
    STAGE_HYPER_HEXAGONER,
    STAGE_HYPER_HEXAGONEST,
    STAGE_COUNT
} StageId;

/* Wall structure (exact raw integer units matching original SuperHexagon binary!) */
#define MAX_WALLS 96

typedef struct {
    s32 dist;      /* raw integer (spawns at 4000 + offset; collision at 150) */
    s32 width;     /* raw integer thickness (standard wall = 200) */
    s16 side;      /* 0..sides-1, or sentinel 20 (sides--), 21 (sides++), 22 (pull-back) */
    u8  active;
} Wall;

/* Palette definition (16-bit BGR555 or 8-bit RGB converted at compile time) */
typedef struct {
    u8 r, g, b;
} Rgb8;

typedef struct {
    Rgb8 bg1;       /* dark background wedge */
    Rgb8 bg2;       /* light background wedge */
    Rgb8 bg3;       /* odd wedge (for 5-sided pentagon) */
    Rgb8 center;    /* center polygon interior */
    Rgb8 wall;      /* walls + center border + accent */
    Rgb8 player;    /* player triangle */
    Rgb8 accent;    /* highlight / HUD accent */
} StagePal;

/* Stage metadata & tuning */
typedef struct {
    const char *name;
    const char *difficulty;
    u8  music_track;        /* 1..5 */
    u8  is_hyper;
    u8  base_stage;         /* 0..2 for hyper variants */
    u8  pal_index_start;    /* index into palettes table */
    u8  pal_count;          /* number of alternating palettes */
    s16 pal_cycle_frames;   /* frames per palette lerp cycle */
    s16 wall_speed;         /* Q8 units per frame */
    s16 rot_speed;          /* Q8 angle units per frame (512 = 360 deg) */
    s16 rot_accel_max;      /* max spin multiplier */
    s16 tilt_max;           /* max vertical perspective squash (0..128) */
    s16 tilt_speed;         /* tilt oscillation speed */
    u8  can_morph_sides;    /* Hexagonest / Hyper Hexagonest flip 6/5/4 */
    u8  unlock_req_stage;   /* stage to beat 60s to unlock (0xFF = always unlocked) */
} StageInfo;

extern const StageInfo g_stages[STAGE_COUNT];
extern const StagePal  g_palettes[];
extern const int       g_palette_count;

/* Wave spawner API (src/waves.c) - exact SuperHexagon binary wave engine */
void waves_reset(int stage, int sides);
void waves_escalate_to_hyper(int new_base_stage);
void waves_clear_all(void);
void waves_update(int stage, s32 *wall_speed_out, int *rot_mode_out, u32 survive_frames);
void waves_update_ending(u32 elapsed_ms, int sides, int morph_state, s32 wall_speed);
void waves_spawn_wall(int side, s32 dist_raw, s32 width_raw);
void waves_spawn_solid_ring(int sides, s32 dist_raw, s32 width_raw);
int  waves_get_sides(void);
void waves_set_sides(int sides);
int  waves_get_wave_index(void);
int  waves_get_rot_mode(void);
bool waves_consume_spinburst(void);
bool waves_consume_zoom_pulse(void);
bool waves_consume_sway(void);
bool waves_consume_rot_flip(void);
void waves_on_sentinel(int lane);

/* Global wall buffer */
extern Wall g_walls[MAX_WALLS];

/* Core game API (src/game.c) */
void game_init(void);
void game_update(u16 keys_held, u16 keys_down);
void game_render(void);

/* Exact binary graphicsclass palette engine (src/palettes.c) */
void pal_set(int pal_id, bool immediate);
void pal_change(int target_pal_id);
void pal_tick(void);
void pal_apply_with_t(int t_0to255);
void pal_apply_cur(void);
int  pal_get_current(void);
int  pal_get_changepal_state(void);
void pal_apply_flashlight(void);
void pal_apply_title_gray(void);
void pal_apply_warning_red(void);
int  pal_stage_start_id(int stage);

#endif
