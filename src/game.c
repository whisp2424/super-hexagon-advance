#include "game.h"
#include "raster.h"
#include "math_lut.h"
#include "audio.h"
#include "obj_font.h"
#include "sram.h"
#include "logo_data.h"
#include "beat_data.h"

/* Global wall pool in zero-waitstate IWRAM (96 * 12B = 1,152B) */
IWRAM_BSS Wall g_walls[MAX_WALLS];

/* Exact PC world coordinates (768x480 scaled 1/3 -> fov = 236 on 240x160 GBA!) */
#define Q8(x)             ((s32)((x) * 256))
#define CENTER_X          (SCREEN_W / 2)
#define CENTER_Y          (SCREEN_H / 2)
#define BASE_INNER_R      40       /* exact binary center_r = 40 */
#define GAMEOVER_INNER_R  320      /* exact binary Game Over center_r = 320 */
#define CENTER_BORDER     10       /* exact binary restart() [game+0x100] = 10 -> crisp unbroken outline! */
#define PLAYER_ORBIT_GAP  14       /* exact binary +14 */
#define PLAYER_TRI_R      8        /* exact binary radius = 8 */

/* Player angular speeds from binary: 7 deg/frame (0,1,3,4), 9 deg/frame (2,5) */
#define SPEED_7DEG_Q8 2549
#define SPEED_9DEG_Q8 3277

/* Random music restart offsets (samples @ 26758 Hz) matching musicclass::play */
static const u32 s_offsets_m1[4] = { 0u, 735230u, 2151580u, 2943380u };
static const u32 s_offsets_m2[4] = { 0u, 775982u, 1177352u, 1538585u };
static const u32 s_offsets_m3[3] = { 0u, 802740u, 1204110u };

/* Title menu items */
#define TITLE_ITEM_START   0
#define TITLE_ITEM_SCORES  1
#define TITLE_ITEM_OPTIONS 2
#define TITLE_ITEM_CREDITS 3
#define TITLE_ITEM_COUNT   4

static const char *const s_title_items[TITLE_ITEM_COUNT] = {
    "START GAME", "HIGH SCORES", "OPTIONS", "CREDITS"
};

/* Options menu rows (clean, matching PC Super Hexagon) */
#define OPT_CONTROLS 0
#define OPT_MUSIC    1
#define OPT_SFX      2
#define OPT_DELETE   3
#define OPT_COUNT    4

/* Exact ordered tester credits matching PC Credits Pages 2 (12) and 3 (10) */
static const char *const s_testers_p1[12] = {
    "ADAM SALTSMAN", "ALAN HAZELDEN", "ANDI MCCLURE", "ANDY MOORE",
    "BENNETT FODDY", "BRANDON BOYER", "BRANDON ROTHWEILER",
    "BRANDON WILLIAMSON", "CHRISTIAN DE CHENU", "COLIN NORTHWAY",
    "DAVID DING", "IAN SNYDER"
};
static const char *const s_testers_p2[10] = {
    "JASPER BYRNE", "JEREMY PENNER", "JOHN POLSON",
    "KEVIN MESSMAN", "NAOMI CLARK", "HAYDEN SCOTT-BARON",
    "NICOLAI TROSHINSKY", "RUARI O'SULLIVAN", "SOPHIE HOULDEN",
    "STEPHEN LAVELLE"
};

/* Game state */
static GameState s_state = STATE_TITLE;
static int s_stage = STAGE_HEXAGON;
static int s_sides = 6;
static int s_title_cursor = TITLE_ITEM_START;
static int s_title_overlay = 0;      /* 0 = main, 1 = leaderboard, 2 = credits, 3 = options */
static int s_scores_stage = 0;
static int s_scores_return_select = 0;
static int s_credits_page = 0;       /* 0..2 locked, 0..3 unlocked (Page 4/4 = Rewatch Ending) */
static int s_opt_cursor = 0;
static int s_opt_delete_confirm = 0; /* 0 = idle, 1 = PAL 101 confirm wipe */
static bool s_first_play_done = false;

/* Exact binary 3D camera & world transform (transformscene + updatevisualeffects) */
static s32 s_world_angle_q8 = 0;     /* board_rot in Q8 angle512 units (364 = 1.0 deg) */
static int s_rot_mode = 1;           /* exact 0..8 rotation mode from binary */
static s32 s_wall_speed_raw = 22;    /* exact raw speed (22..40) from binary */
static int s_active_base_stage = 0;  /* 0/1/2 (escalates at 180s -> Hyper Hexagoner -> Hyper Hexagonest) */
static u32 s_stage_timer = 0;        /* exact binary [game+0x2894]: starts 0/3600, -=7200 on escalation! */
static bool s_stage_escalated = false;
static bool s_void_triggered = false;
static int  s_void_escape_state = 0; /* [game+0x5454]: 0=off, 1=pending Void escape (1st normal Hexagonest win), 2=active Void escape */
static bool s_void_wave_spawned = false;
static bool s_lane_swap = false;     /* [game+0x53fc]: alternating lane flip every 45f */
static int s_center_r = BASE_INNER_R;/* exact PC world units: 40 gameplay -> 320 Game Over */
static int s_beat_pulse = 0;         /* exact binary beat_pulse (0..60) from music envelope */
static int s_tilt_y = 0;             /* [game+0x53dc] degrees (0..55), seekangle ±1 deg/f */
static int s_otis_angle = 0;         /* [game+0x5410] degrees (-20..+20), otisrotate() */
static int s_sway_state = 0;         /* [game+0x53ec] 0=off, 1/20/21 (+24°), 2/22/23 (-24°) */
static int s_sway_angle = 0;         /* [game+0x53f4] degrees (-24..+24) */
static int s_sway_timer = 0;         /* [game+0x53f0] hold counter (60f) */
static int s_zoom_state = 0;         /* [game+0x53e0] 0=idle, 1=out(+20->400), 2=in(-20->0) */
static int s_zoom_z_offset = 0;      /* [game+0x53e8] added to cam_z (0..400) */
static int s_spinburst_state = 0;    /* [game+0x53f8] 1=init, 2/3/4 CW, 5/6/7 CCW */
static int s_spinburst_t = 0;        /* [game+0x5400] spinburst phase timer */
static int s_select_pal_timer = 0;   /* Stage Select 120f rainbow preview timer */

/* Beat, glow, flashlight, and UI animations */
static u32 s_frame_counter = 0;
static u32 s_survive_frames = 0;
static int s_flashlight_timer = 0;   /* exact 5-frame (10f ending) all-white flash from original */
static int s_glow = 2;               /* helpclass::updateglow: bounces 2..62 at +/-2/frame */
static int s_glow_dir = 2;
static int s_death_timer = 0;
static bool s_death_is_suicide = false;
static int s_win_flag = 0;           /* 0=normal, 1=level complete, 2=game complete, 3=ending pending */
static int s_win_lockout_timer = 0;  /* exact 60f (1.0s) lockout on win/game-complete screens */

/* Secret Ending state machine (VBlank-locked for zero drift + exact Phases 0..15 + 101) */
static u32 s_ending_start_vblank = 0;
static u32 s_ending_ms = 0;
static int s_ending_phase = 0;
static int s_ending_wait = 0;
static int s_ending_otis_mode = 0;   /* 0=flat(0°), 1=otisrotate(20°), 2=tilt(30°) */
static int s_ending_finale_state = 0;/* 0=running, 1=expanding hex, 2=GAME COMPLETE overlay */
static int s_ending_finale_timer = 0;

/* Ranks, HUD progress bar & banners (exact morph-hud-exact-spec.md §2.2) */
static int s_stage_best_rank = 0;    /* highest rank achieved on stage prior to this run */
static int s_last_rank = 0;          /* current run's rank milestone (0..5) */
static int s_levelup_banner_timer = 0;    /* 90f on rank-up */
static int s_new_record_banner_timer = 0; /* 45f on new PB */
static int s_hud_slide_anim = 0;          /* 30 -> 0 at -3/frame */
static u32 s_bar_start = 0;
static u32 s_bar_end = 600;
static int s_last_lb_rank = -1;
static bool s_new_best = false;
static bool s_new_best_chime = false;
static bool s_input_lock = false;
static bool s_unlocked_msg = false;
static bool s_won_60s = false;
static bool s_rank6_triggered = false;

/* Exact morphing state machine (morph-hud-exact-spec.md §1.1):
 * morph_state: 0=idle, 1=shrink(6->5/5->4), 2=grow-init, 3=grow, 4=go-grow-init, 5=go-grow
 * morph_cooldown: 20f refreshed every morph frame -> freezes walls & wave timer for 30-31f! */
static s32 s_side_shrink_q8 = 0;     /* 0..256 (0.0..1.0) */
static int s_morph_state = 0;
static int s_morph_cooldown = 0;

/* UI press/slide & Stage Select switch animations */
static int s_select_switch_timer = 0; /* -10..+10 linear 6 deg/frame spin (60 deg total) */
static int s_select_switch_dir = 0;   /* -1=left, +1=right */
static int s_btn_left_press = 0;
static int s_btn_right_press = 0;
static int s_gameover_slide = 0;      /* 10 -> 0 over 10 frames (exact ui_slide) */
static int s_select_enter_slide = 0;

/* Player state */
static s32 s_player_angle_q8 = 0;
static s32 s_player_last_angle_q8 = 0;
static int s_player_lean = 0;         /* -10..+10 */
static int s_last_move_dir = 1;       /* Last-input-priority SOCD for crisp B/A & L/R reversals */
static bool s_player_alive = true;

/* Exact rank names, thresholds & unlock hints */
static const char *const s_rank_names[6] = {
    "POINT", "LINE", "TRIANGLE", "SQUARE", "PENTAGON", "HEXAGON"
};
static const char *const s_base_names[3] = {
    "HEXAGON", "HEXAGONER", "HEXAGONEST"
};
static const char *const s_unlock_hints[3] = {
    "COMPLETE HEXAGON TO UNLOCK",
    "COMPLETE HEXAGONER TO UNLOCK",
    "COMPLETE HEXAGONEST TO UNLOCK"
};
static const u32 s_rank_frames[6] = {
    0, 10 * 60, 20 * 60, 30 * 60, 45 * 60, 60 * 60
};
static const u32 s_rank_next_threshold[6] = {
    10 * 60, 20 * 60, 30 * 60, 45 * 60, 60 * 60, 120 * 60
};
static const SfxId s_rank_sfx[6] = {
    SFX_BEGIN, SFX_LINE, SFX_TRIANGLE, SFX_SQUARE, SFX_PENTAGON, SFX_HEXAGON
};

static int get_rank_for_frames(u32 frames) {
    int r = 0;
    for (int i = 1; i < 6; i++) {
        if (frames >= s_rank_frames[i]) r = i;
    }
    return r;
}

static bool stage_is_unlocked(int stage) {
    if (g_save.save_100_active) return true;
    u8 req = g_stages[stage].unlock_req_stage;
    if (req == 0xFF) return true;
    return g_save.best_frames[req] >= (60u * 60u);
}

static bool all_levels_unlocked(void) {
    return g_save.save_100_active || g_save.ending_seen ||
           (g_save.best_frames[STAGE_HYPER_HEXAGONEST] >= 3600u);
}

static u32 pick_music_offset(int track_1to5) {
    if (!s_first_play_done) {
        s_first_play_done = true;
        return 0;
    }
    if (track_1to5 == 1) return s_offsets_m1[rng_range(4)];
    if (track_1to5 == 2) return s_offsets_m2[rng_range(4)];
    if (track_1to5 == 3) return s_offsets_m3[rng_range(3)];
    return 0;
}

/* Exact PC Super Hexagon time format: <total_seconds>:<frames 00..59> (e.g. 3:11, 79:59, 121:37) */
static void format_time_split(char *sec_buf, char *sub_buf, u32 frames) {
    u32 secs = frames / 60u;
    u32 sub  = frames % 60u;
    if (secs > 999u) secs = 999u;
    if (secs >= 100u) {
        sec_buf[0] = (char)('0' + (secs / 100u));
        sec_buf[1] = (char)('0' + ((secs / 10u) % 10u));
        sec_buf[2] = (char)('0' + (secs % 10u));
        sec_buf[3] = '\0';
    } else if (secs >= 10u) {
        sec_buf[0] = (char)('0' + (secs / 10u));
        sec_buf[1] = (char)('0' + (secs % 10u));
        sec_buf[2] = '\0';
    } else {
        sec_buf[0] = (char)('0' + secs);
        sec_buf[1] = '\0';
    }
    sub_buf[0] = ':';
    sub_buf[1] = (char)('0' + (sub / 10u));
    sub_buf[2] = (char)('0' + (sub % 10u));
    sub_buf[3] = '\0';
}

static void format_time(char *buf, u32 frames) {
    char sb[8], fb[8];
    format_time_split(sb, fb, frames);
    int p = 0;
    for (int i = 0; sb[i]; i++) buf[p++] = sb[i];
    for (int i = 0; fb[i]; i++) buf[p++] = fb[i];
    buf[p] = '\0';
}

static inline int deg_to_512(int deg) {
    return ((deg * 364) >> 8) & ANGLE_MASK;
}

static inline s32 wrap_angle_q8(s32 a) {
    const s32 full = ANGLE_MAX << 8;
    while (a < 0) a += full;
    while (a >= full) a -= full;
    return a;
}

static void build_cam3d(Cam3D *cam, int cx, int cy, int tilt_y_deg, int xrot_deg,
                        int center_r, int zoom_z_offset, int extra_z) {
    int ty_a = deg_to_512(tilt_y_deg);
    int rx_a = deg_to_512(xrot_deg);
    cam->cx = cx;
    cam->cy = cy;
    cam->cos_ty = fx_cos(ty_a);
    cam->sin_ty = fx_sin(ty_a);
    cam->cos_rx = fx_cos(rx_a);
    cam->sin_rx = fx_sin(rx_a);
    s32 cz = 850 + extra_z - 5 * tilt_y_deg + zoom_z_offset;
    if (center_r > 250) cz += 4 * (center_r - 250);
    cam->cam_z = cz;
    cam->fov_x = 236;
    cam->fov_y = 236;
}

static inline int side_angle(int i, int sides, int world_ang_512) {
    static const s32 exact_step[7] = { 0, 0, 0, 43691, 32768, 26214, 21845 };
    return (world_ang_512 + ((i * exact_step[sides]) >> 8)) & ANGLE_MASK;
}

/* Exact binary sector mapping: integer floor(angle / (full / sides)), NEVER uses side_shrink! */
static int angle_to_side(int rel_angle_512, int sides) {
    int a = rel_angle_512 & ANGLE_MASK;
    int s = (a * sides) >> 9;
    if (s >= sides) s = sides - 1;
    return s;
}

/* Precompute morph step ONCE per frame (0 divisions normally, 1 division during 10f morph!) */
static s32 compute_morph_step_q8(int sides) {
    static const s32 exact_step[7] = { 0, 0, 0, 43691, 32768, 26214, 21845 };
    if (s_side_shrink_q8 <= 0) {
        return exact_step[sides];
    }
    s32 denom = (sides << 8) - s_side_shrink_q8;
    if (denom < 256) denom = 256;
    return (ANGLE_MAX << 16) / denom;
}

/* Exact binary camera helpers: seekangle, otisrotate, nullotisrotate, sway, zoom, spinburst */
static void seek_tilt_y(int target) {
    if (s_tilt_y < target) s_tilt_y++;
    else if (s_tilt_y > target) s_tilt_y--;
}

static void otis_rotate_tick(void) {
    int target;
    if (s_rot_mode == 0) target = -10;
    else if (s_rot_mode == 1) target = 10;
    else if ((s_rot_mode & 1) == 0) target = -20;
    else target = 20;
    if (s_otis_angle < target) s_otis_angle++;
    else if (s_otis_angle > target) s_otis_angle--;
}

static void null_otis_rotate_tick(void) {
    if (s_otis_angle < 0) s_otis_angle++;
    else if (s_otis_angle > 0) s_otis_angle--;
}

static void update_sway_zoom_spinburst(void) {
    /* Sway state machine (0x441a00: +/-1 deg every 4th frame to +/-24 deg, hold 60f, return) */
    if (s_sway_state != 0) {
        bool tick4 = ((s_frame_counter & 3u) == 0);
        switch (s_sway_state) {
            case 1:
                if (tick4) {
                    s_sway_angle++;
                    if (s_sway_angle >= 24) { s_sway_angle = 24; s_sway_timer = 60; s_sway_state = 20; }
                }
                break;
            case 20:
                if (--s_sway_timer <= 0) s_sway_state = 21;
                break;
            case 21:
                if (tick4) {
                    s_sway_angle--;
                    if (s_sway_angle <= 0) { s_sway_angle = 0; s_sway_state = 0; }
                }
                break;
            case 2:
                if (tick4) {
                    s_sway_angle--;
                    if (s_sway_angle <= -24) { s_sway_angle = -24; s_sway_timer = 60; s_sway_state = 22; }
                }
                break;
            case 22:
                if (--s_sway_timer <= 0) s_sway_state = 23;
                break;
            case 23:
                if (tick4) {
                    s_sway_angle++;
                    if (s_sway_angle >= 0) { s_sway_angle = 0; s_sway_state = 0; }
                }
                break;
            default:
                s_sway_state = 0;
                break;
        }
    }

    /* Smooth zoom Z offset (1: +20 -> 400, 2: -20 -> 0) */
    if (s_zoom_state == 1) {
        s_zoom_z_offset += 20;
        if (s_zoom_z_offset >= 400) { s_zoom_z_offset = 400; s_zoom_state = 2; }
    } else if (s_zoom_state == 2) {
        s_zoom_z_offset -= 20;
        if (s_zoom_z_offset <= 0) { s_zoom_z_offset = 0; s_zoom_state = 0; }
    }
}

/* Exact binary 60Hz beat pulse update from .rodata music envelopes! */
static void update_beat_pulse(int base_stage, bool is_select) {
    int target = 0;
    if (is_select) {
        target = 60;
    } else {
        int trk = audio_get_music_track();
        if (trk >= 1 && trk <= 5) {
            u32 fidx = audio_get_music_frame60();
            int raw = (int)beat_get_raw(trk, fidx);
            if (base_stage == 2) {
                target = (s_morph_cooldown > 0) ? 20 : (raw / 3);
            } else {
                target = raw >> 1; /* exact raw * 0.5 for Hexagon, Hexagoner, Ending */
            }
        }
    }
    if (target > s_beat_pulse) {
        s_beat_pulse = target;
    } else if (s_beat_pulse > 0) {
        s_beat_pulse--;
    }
    if (s_beat_pulse > 0) {
        s_beat_pulse--;
    }
}

/* Advance exact morph state machine (updatevisualeffects @ 0x4415d0) */
static void update_morph_machine(void) {
    if (s_morph_cooldown > 0) {
        s_morph_cooldown--;
    }
    switch (s_morph_state) {
        case 1: /* Shrink (6->5 or 5->4), refreshes morph_cooldown=20 every frame! */
            s_morph_cooldown = 20;
            s_side_shrink_q8 += 26; /* 0.1 * 256 */
            if (s_side_shrink_q8 >= 256) {
                s_side_shrink_q8 = 0;
                if (s_sides > 4) s_sides--;
                waves_set_sides(s_sides);
                s_morph_state = 0;
            }
            break;
        case 2: /* Grow-init (4->5 or 5->6) */
            s_morph_cooldown = 20;
            if (s_sides >= 6) {
                s_morph_state = 0;
            } else {
                s_sides++;
                waves_set_sides(s_sides);
                s_side_shrink_q8 = 256;
                s_morph_state = 3;
            }
            break;
        case 3: /* Grow animation (1.0 -> 0.0 over 10 frames), refreshes morph_cooldown=20! */
            s_morph_cooldown = 20;
            s_side_shrink_q8 -= 26;
            if (s_side_shrink_q8 <= 0) {
                s_side_shrink_q8 = 0;
                s_morph_state = 0;
            }
            break;
        case 4: /* Game Over / Ending silent grow-init (NO morph_cooldown) */
            if (s_sides >= 6) {
                s_morph_state = 0;
            } else {
                s_sides++;
                waves_set_sides(s_sides);
                s_side_shrink_q8 = 256;
                s_morph_state = 5;
            }
            break;
        case 5: /* Game Over / Ending silent grow animation */
            s_side_shrink_q8 -= 26;
            if (s_side_shrink_q8 <= 0) {
                s_side_shrink_q8 = 0;
                s_morph_state = 0;
            }
            break;
        default:
            break;
    }
}

/* Skewed arrow buttons matching PC Super Hexagon */
static void draw_arrow_button_left(int x, int y, bool pressed, u8 fill, u8 border, u8 arrow_col, u8 shadow_col) {
    const int w = 36, h = 24, skew = 9;
    int px = pressed ? -2 : 0;
    int py = pressed ?  2 : 0;
    fb_fill_quad(x - 3, y + 3, x + w - 3, y + 3,
                 x + w + skew - 3, y + h + 3, x + skew - 3, y + h + 3, shadow_col);
    fb_fill_quad(x + px - 2, y + py - 2, x + w + px + 2, y + py - 2,
                 x + w + skew + px + 2, y + h + py + 2, x + skew + px - 2, y + h + py + 2, border);
    fb_fill_quad(x + px, y + py, x + w + px, y + py,
                 x + w + skew + px, y + h + py, x + skew + px, y + h + py, fill);
    int ax = x + px + skew / 2 + 7;
    int ay = y + py + h / 2;
    fb_fill_tri(ax, ay, ax + 11, ay - 7, ax + 7, ay, arrow_col);
    fb_fill_tri(ax, ay, ax + 7, ay, ax + 11, ay + 7, arrow_col);
    fb_fill_quad(ax + 6, ay - 3, ax + 22, ay - 3, ax + 25, ay + 3, ax + 9, ay + 3, arrow_col);
}

static void draw_arrow_button_right(int x, int y, bool pressed, u8 fill, u8 border, u8 arrow_col, u8 shadow_col) {
    const int w = 36, h = 24, skew = 9;
    int px = pressed ? 2 : 0;
    int py = pressed ? 2 : 0;
    fb_fill_quad(x + skew + 3, y + 3, x + w + skew + 3, y + 3,
                 x + w + 3, y + h + 3, x + 3, y + h + 3, shadow_col);
    fb_fill_quad(x + skew + px - 2, y + py - 2, x + w + skew + px + 2, y + py - 2,
                 x + w + px + 2, y + h + py + 2, x + px - 2, y + h + py + 2, border);
    fb_fill_quad(x + skew + px, y + py, x + w + skew + px, y + py,
                 x + w + px, y + h + py, x + px, y + h + py, fill);
    int ax = x + px + skew / 2 + w - 7;
    int ay = y + py + h / 2;
    fb_fill_tri(ax, ay, ax - 11, ay - 7, ax - 7, ay, arrow_col);
    fb_fill_tri(ax, ay, ax - 7, ay, ax - 11, ay + 7, arrow_col);
    fb_fill_quad(ax - 22, ay - 3, ax - 6, ay - 3, ax - 9, ay + 3, ax - 25, ay + 3, arrow_col);
}

static void draw_trapezoid_banner(int cx, int y, int top_w, int bot_w, int h, u8 fill, u8 border, u8 shadow_col) {
    int tl = cx - top_w / 2, tr = cx + top_w / 2;
    int bl = cx - bot_w / 2, br = cx + bot_w / 2;
    if (shadow_col != 0xFF) {
        fb_fill_htrap(y + 2, y + h + 2, tl + 2, bl + 2, tr + 2, br + 2, shadow_col);
    }
    if (border != fill) {
        fb_fill_htrap(y - 2, y + h + 2, tl - 2, bl - 2, tr + 2, br + 2, border);
    }
    fb_fill_htrap(y, y + h, tl, bl, tr, br, fill);
}

static void draw_corner_tab_left(int w, int h, int slant, u8 fill, u8 border) {
    if (border != fill) {
        fb_fill_htrap(0, h + 2, 0, 0, w + 2, w - slant + 2, border);
    }
    fb_fill_htrap(0, h, 0, 0, w, w - slant, fill);
}

static void draw_corner_tab_right(int w, int h, int slant, u8 fill, u8 border) {
    if (border != fill) {
        fb_fill_htrap(0, h + 2, SCREEN_W - w - 2, SCREEN_W - w + slant - 2, SCREEN_W - 1, SCREEN_W - 1, border);
    }
    fb_fill_htrap(0, h, SCREEN_W - w, SCREEN_W - w + slant, SCREEN_W - 1, SCREEN_W - 1, fill);
}

/* Exact gameclass::drawlevel(cx, cy, rank, rot, r) with Q4 rounding for symmetric small shapes! */
static void draw_rank_icon(int cx, int cy, int rank, int rot_512, u8 col) {
    if (rank < 0) rank = 0;
    if (rank > 5) rank = 5;
    if (rank == 0) {
        /* POINT: crisp symmetric rotating diamond (r=2.5px -> 5x5px) */
        int dx = (40 * fx_cos(rot_512) + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4);
        int dy = (40 * fx_sin(rot_512) + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4);
        fb_fill_quad(cx + dx, cy + dy, cx - dy, cy + dx,
                     cx - dx, cy - dy, cx + dy, cy - dx, col);
    } else if (rank == 1) {
        /* LINE: rotating diameter bar (r=7.5px) */
        int a0 = rot_512 & ANGLE_MASK;
        int dx = (120 * fx_cos(a0) + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4);
        int dy = (120 * fx_sin(a0) + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4);
        fb_line(cx - dx, cy - dy, cx + dx, cy + dy, col);
        fb_line(cx - dx + 1, cy - dy, cx + dx + 1, cy + dy, col);
    } else {
        /* TRIANGLE..HEXAGON: hollow rotating regular n-gon ring (r_in=6.25, r_out=8.25) */
        int n = rank + 1;
        Pt2D pi[6], po[6];
        for (int k = 0; k < n; k++) {
            int a = (rot_512 + (k * ANGLE_MAX) / n) & ANGLE_MASK;
            s32 ca = fx_cos(a), sa = fx_sin(a);
            pi[k].x = (s16)(cx + ((100 * ca + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
            pi[k].y = (s16)(cy + ((100 * sa + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
            po[k].x = (s16)(cx + ((132 * ca + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
            po[k].y = (s16)(cy + ((132 * sa + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
        }
        for (int k = 0; k < n; k++) {
            int j = (k + 1 < n) ? (k + 1) : 0;
            fb_fill_quad(pi[k].x, pi[k].y, pi[j].x, pi[j].y, po[j].x, po[j].y, po[k].x, po[k].y, col);
        }
    }
}

/* Exact Secret Ending initialization (gameclass::secretending @ 0x440c40) */
static void start_ending_sequence(void) {
    s_state = STATE_ENDING;
    s_ending_start_vblank = g_irq_vblank_count;
    s_ending_ms = 0;
    s_ending_phase = 0;
    s_ending_wait = 0;
    s_ending_otis_mode = 0;
    s_ending_finale_state = 0;
    s_ending_finale_timer = 0;
    s_win_flag = 3;
    s_win_lockout_timer = 0;
    s_flashlight_timer = 10; /* exact 10-frame white flash from secretending() */
    s_sides = 6;
    s_side_shrink_q8 = 0;
    s_morph_state = 0;
    s_morph_cooldown = 0;
    s_wall_speed_raw = 0;
    s_rot_mode = 8;          /* seek 30 deg upright flat-top */
    s_world_angle_q8 = (43 << 8); /* ~30 deg */
    s_tilt_y = 0;            /* flat 2D opening matching ending.webm 00:00..00:46 */
    s_otis_angle = 0;
    s_sway_state = 0;
    s_sway_angle = 0;
    s_zoom_state = 0;
    s_zoom_z_offset = 0;
    s_spinburst_state = 0;
    s_spinburst_t = 0;
    s_center_r = 200;        /* shrinks 200 -> 40 at -20/f over 8 frames like binary! */
    s_beat_pulse = 0;
    s_player_lean = 0;
    s_input_lock = true;
    waves_clear_all();
    waves_set_sides(6);

    pal_set(30, true);       /* exact PAL 30 pure black/white */
    audio_play_music(5, 0, false); /* NEVER loops! */
    audio_play_sfx_priority(SFX_START, 0);
    pal_apply_flashlight();
}

static void reset_round(bool is_retry) {
    (void)is_retry;
    s_sides = 6;
    waves_reset(s_stage, s_sides);
    s_active_base_stage = g_stages[s_stage].base_stage;
    s_stage_timer = g_stages[s_stage].is_hyper ? 3600u : 0u;
    s_stage_escalated = false;
    s_void_triggered = false;
    s_void_escape_state = 0;
    s_void_wave_spawned = false;
    s_lane_swap = (s_active_base_stage != 0); /* OFF on Hexagon/Hyper Hex, ON on Hexagoner/Hexagonest! */
    s_survive_frames = 0;
    s_stage_best_rank = get_rank_for_frames(g_save.best_frames[s_stage]);
    s_last_rank = 0;
    s_levelup_banner_timer = 0;
    s_new_record_banner_timer = 0;
    s_hud_slide_anim = 0;
    s_bar_start = 0;
    if (s_stage_best_rank >= 5 && g_save.best_frames[s_stage] > 0) {
        s_bar_end = g_save.best_frames[s_stage];
    } else {
        s_bar_end = s_rank_next_threshold[s_stage_best_rank];
    }
    s_last_lb_rank = -1;
    s_new_best = false;
    s_new_best_chime = false;
    s_unlocked_msg = false;
    s_won_60s = false;
    s_rank6_triggered = false;
    s_win_flag = 0;
    s_win_lockout_timer = 0;
    s_death_is_suicide = false;
    s_side_shrink_q8 = 0;
    s_morph_state = 0;
    s_morph_cooldown = 0;
    s_player_alive = true;
    s_player_angle_q8 = (128 << 8);
    s_player_last_angle_q8 = s_player_angle_q8;
    s_player_lean = 0;
    /* Match exact binary initial rotmode & wall_speed */
    s_rot_mode = g_stages[s_stage].is_hyper ? (4 + rng_range(2))
               : (s_active_base_stage == 2 ? (2 + rng_range(2)) : rng_range(2));
    s_wall_speed_raw = (s_active_base_stage == 2) ? (g_stages[s_stage].is_hyper ? 40 : 35)
                     : (g_stages[s_stage].is_hyper ? 33 : (s_active_base_stage == 1 ? 24 : 22));
    s_tilt_y = 0;
    s_otis_angle = 0;
    s_sway_state = 0;
    s_sway_angle = 0;
    s_sway_timer = 0;
    s_zoom_state = 0;
    s_zoom_z_offset = 0;
    s_spinburst_state = 0;
    s_spinburst_t = 0;
    s_center_r = GAMEOVER_INNER_R; /* exact binary: starts at 320 and zooms in -20/f -> 40! */
    s_beat_pulse = 0;
    s_flashlight_timer = 5;
    s_death_timer = 0;
    s_gameover_slide = 10;

    /* Reset palette cleanly to exact stage start palette (NEVER stale/Hyper before 60s!) */
    pal_set(pal_stage_start_id(s_stage), true);

    /* Exact PC audio on BOTH stage start AND Game Over retry:
     * music.play(track) + playef(start.ogg) + playef(begin.ogg) simultaneously on 2 channels! */
    u32 offset = pick_music_offset(g_stages[s_stage].music_track);
    audio_play_music(g_stages[s_stage].music_track, offset, true);
    audio_play_sfx_priority(SFX_START, 0);
    audio_play_sfx_priority(SFX_BEGIN, 1);
}

void game_init(void) {
    s_state = STATE_TITLE;
    s_stage = STAGE_HEXAGON;
    s_active_base_stage = 0;
    s_lane_swap = false;
    s_scores_stage = STAGE_HEXAGON;
    s_credits_page = 0;
    s_sides = 6;
    s_title_cursor = TITLE_ITEM_START;
    s_title_overlay = 0;
    s_first_play_done = false;
    s_frame_counter = 0;
    s_world_angle_q8 = 40 << 8;
    s_tilt_y = 45;
    s_otis_angle = 0;
    s_sway_state = 0;
    s_sway_angle = 0;
    s_zoom_state = 0;
    s_zoom_z_offset = 0;
    s_spinburst_state = 0;
    s_center_r = BASE_INNER_R;
    s_beat_pulse = 60;
    s_flashlight_timer = 0;
    s_glow = 2;
    s_glow_dir = 2;
    s_select_switch_timer = 0;
    s_select_switch_dir = 0;
    s_select_enter_slide = 0;
    s_select_pal_timer = 0;
    s_btn_left_press = 0;
    s_btn_right_press = 0;
    s_side_shrink_q8 = 0;
    s_morph_state = 0;
    s_morph_cooldown = 0;
    audio_set_music_volume(g_save.music_vol);
    audio_set_sfx_volume(g_save.sfx_vol);
    /* NO music in menus — exact like PC Super Hexagon */
    audio_stop_music();
    audio_play_sfx_priority(SFX_SUPERHEXAGON, 0);
    pal_apply_title_gray();
}

/* Exact Void transition from original binary (0x472c8f..0x472d0b & 0x472285..0x47230b):
 * - Smooth changepal(30) crossfade masked by 10-frame white flashlight()
 * - zoom_state = 1, morph_cooldown = 180 (3s pause), rot_mode = 8 or 9 (upright 30 deg)
 * - clears all walls and starts music4 (NO solid ring unless Void Escape spawns wave 1000!) */
static void enter_void(bool is_escape) {
    s_void_triggered = true;
    pal_change(30);
    s_zoom_state = 1;
    s_morph_cooldown = 180;
    s_flashlight_timer = 10;
    s_spinburst_state = 0;
    s_rot_mode = 8 + rng_range(2);
    waves_clear_all();
    audio_play_music(4, 0, true);
    if (is_escape) {
        s_void_escape_state = 2;
        s_void_wave_spawned = false;
        s_wall_speed_raw = 15;
    }
}

static void trigger_death(bool is_suicide) {
    if (s_state != STATE_PLAYING) return;
    /* Exact binary (0x471598 -> 0x472285): hitting a wall after beating normal Hexagonest
     * for the first time warps you into the Void Escape instead of killing you! */
    if (!is_suicide && s_void_escape_state == 1) {
        enter_void(true);
        return;
    }
    s_void_escape_state = 0;
    s_player_alive = false;
    s_state = STATE_DYING;
    s_death_timer = 1;
    s_death_is_suicide = is_suicide;
    s_flashlight_timer = 5;    /* exact 5-frame all-white flashlight() from binary */
    s_gameover_slide = 10;     /* exact ui_slide = 10.0f -> 0.0f */
    s_input_lock = true;       /* ignore all keys held at death until released! */

    /* Exact binary Frame 0 death audio: 46-frame linear fadeout + die.ogg on ch 0 */
    audio_fadeout_music();
    audio_play_sfx_priority(SFX_DIE, 0);

    bool dirty = false;
    if (s_survive_frames > g_save.best_frames[s_stage]) {
        g_save.best_frames[s_stage] = s_survive_frames;
        s_new_best = true;
        dirty = true;
    }
    s_last_lb_rank = sram_insert_score(s_stage, s_survive_frames, "YOU");
    if (s_stage < 3 && s_survive_frames >= 60u * 60u) {
        if (!g_save.unlocked_hyper[s_stage]) {
            g_save.unlocked_hyper[s_stage] = 1;
            s_unlocked_msg = true;
            dirty = true;
        }
    }
    if (dirty) sram_save();
}

static void trigger_win(void) {
    s_won_60s = true;
    bool was_won = (g_save.best_frames[s_stage] >= (60u * 60u));
    if (s_survive_frames > g_save.best_frames[s_stage]) {
        g_save.best_frames[s_stage] = s_survive_frames;
        s_new_best = true;
    }
    s_last_lb_rank = sram_insert_score(s_stage, s_survive_frames, "YOU");
    if (s_stage < 3 && !g_save.unlocked_hyper[s_stage]) {
        g_save.unlocked_hyper[s_stage] = 1;
        s_unlocked_msg = true;
    }
    /* Exact gameclass::winlevel() @ 0x446e20..0x446ec4:
     * Only FIRST-TIME clears set win_flag (repeat clears leave win_flag == 0). */
    if (!was_won) {
        if (s_stage == STAGE_HYPER_HEXAGONEST) {
            g_save.ending_seen = 1;
            s_win_flag = 3; /* Dying in the Void launches secretending() */
        } else if (s_stage == STAGE_HEXAGONEST) {
            s_win_flag = 2;          /* GAME COMPLETE */
            s_void_escape_state = 1; /* Next wall hit warps into Void Escape (wave 1000) */
        } else {
            s_win_flag = 1;          /* LEVEL COMPLETE */
        }
    }
    sram_save();
}

/* Exact binary rotation & spinburst update (updatevisualeffects @ 0x441780..0x4422dd) */
static void update_rotation_and_camera(int base_stage, bool playing) {
    update_sway_zoom_spinburst();

    if (!playing) {
        s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 + 364); /* +1 deg/f on Game Over */
        return;
    }

    /* Stage-specific 3D camera tilt & otisrotate() */
    if (s_state == STATE_PLAYING) {
        if (base_stage == 0) {
            seek_tilt_y(30);
            null_otis_rotate_tick();
        } else if (base_stage == 1) {
            seek_tilt_y(20);
            otis_rotate_tick(); /* EXACT Hexagoner full 3D camera rotation/roll! */
        } else {
            seek_tilt_y(0);
            null_otis_rotate_tick();
        }
    }

    /* Spinburst overrides normal rot_mode (0x441780):
     * 1: pick CW(2) or CCW(5)
     * 2/5: accel += 0.5*t deg/f until t>=14 -> 3/6
     * 3/6: fast  += 7.0 deg/f until t>=45 -> 4/7 (t=10)
     * 4/7: decel += 0.5*t deg/f until t<=0  -> 0 */
    if (s_spinburst_state != 0) {
        s32 step_q8 = 0;
        switch (s_spinburst_state) {
            case 1:
                s_spinburst_t = 0;
                s_spinburst_state = (s_rot_mode & 1) ? 2 : 5;
                break;
            case 2:
                s_spinburst_t++;
                step_q8 = s_spinburst_t * 182; /* +0.5*t deg/f */
                if (s_spinburst_t >= 14) s_spinburst_state = 3;
                break;
            case 3:
                s_spinburst_t++;
                step_q8 = 7 * 364; /* +7.0 deg/f */
                if (s_spinburst_t >= 45) { s_spinburst_state = 4; s_spinburst_t = 10; }
                break;
            case 4:
                s_spinburst_t--;
                step_q8 = s_spinburst_t * 182;
                if (s_spinburst_t <= 0) s_spinburst_state = 0;
                break;
            case 5:
                s_spinburst_t++;
                step_q8 = -(s_spinburst_t * 182);
                if (s_spinburst_t >= 14) s_spinburst_state = 6;
                break;
            case 6:
                s_spinburst_t++;
                step_q8 = -(7 * 364);
                if (s_spinburst_t >= 45) { s_spinburst_state = 7; s_spinburst_t = 10; }
                break;
            case 7:
                s_spinburst_t--;
                step_q8 = -(s_spinburst_t * 182);
                if (s_spinburst_t <= 0) s_spinburst_state = 0;
                break;
            default:
                s_spinburst_state = 0;
                break;
        }
        s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 + step_q8);
        return;
    }

    /* Exact binary rotation modes: DIRECT angular velocity (instant snappy flips!) */
    s32 step_q8 = 364;
    switch (s_rot_mode) {
        case 0: step_q8 = -364;  break;
        case 1: step_q8 =  364;  break;
        case 2: step_q8 = -728;  break;
        case 3: step_q8 =  728;  break;
        case 4: step_q8 = -1092; break;
        case 5: step_q8 =  1092; break;
        case 6: step_q8 = -1456; break;
        case 7: step_q8 =  1456; break;
        default: {
            /* Mode 8/9: seek 30 deg (43 angle512 units) at 4 deg/frame */
            const s32 target_q8 = (43 << 8);
            s32 diff = target_q8 - s_world_angle_q8;
            if (diff > (256 << 8)) diff -= (512 << 8);
            if (diff < -(256 << 8)) diff += (512 << 8);
            if (diff > 1456) step_q8 = 1456;
            else if (diff < -1456) step_q8 = -1456;
            else {
                s_world_angle_q8 = target_q8;
                return;
            }
            break;
        }
    }
    s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 + step_q8);
}

static void update_walls_and_collision(void) {
    /* Advance morph state machine FIRST (exact order of updatevisualeffects @ 0x4415d0) */
    update_morph_machine();
    s_sides = waves_get_sides();

    /* While morph_cooldown > 0: FREEZE ALL WALL MOVEMENT AND PAUSE WAVE SPAWNS! */
    bool frozen = (s_morph_cooldown > 0);
    if (!frozen) {
        if (s_void_escape_state == 2) {
            /* Exact Void Escape (0x471297, 0x47222a -> 0x42eec0): slow closing 6-lane wall (wave 1000) */
            s_wall_speed_raw = 15;
            if (!s_void_wave_spawned) {
                s_void_wave_spawned = true;
                waves_spawn_solid_ring(6, 4000, 5000);
            }
        } else {
            int eff_stage = (s_stage_escalated || g_stages[s_stage].is_hyper)
                            ? (s_active_base_stage + 3) : s_active_base_stage;
            u32 wave_t = (s_stage_timer >= 3600u && (s_stage_escalated || g_stages[s_stage].is_hyper))
                         ? (s_stage_timer - 3600u) : s_stage_timer;
            waves_update(eff_stage, &s_wall_speed_raw, &s_rot_mode, wave_t);
            if (waves_consume_spinburst()) {
                s_spinburst_state = 1;
            }
            if (waves_consume_zoom_pulse()) {
                s_zoom_state = 1;
            }
            if (waves_consume_sway() && s_sway_state == 0) {
                s_sway_state = 1 + rng_range(2);
            }
            if (waves_consume_rot_flip()) {
                if (s_beat_pulse < 12) s_beat_pulse = 12;
            }
            s_sides = waves_get_sides();
        }
    }

    int cur_side = angle_to_side(s_player_angle_q8 >> 8, s_sides);
    s32 hit_min = 145 - s_wall_speed_raw;

    /*
     * Exact binary collision pass BEFORE advancing walls (0x47100c..0x4710a2 -> 0x471afc):
     * Checking all walls at a consistent timestamp before moving prevents unfair
     * half-moved deaths during lateral side-wall deflection!
     */
    for (int i = 0; i < MAX_WALLS; i++) {
        const Wall *w = &g_walls[i];
        if (!w->active || w->side >= 20) continue;
        if (w->side == cur_side && w->dist <= 150) {
            if (w->dist >= hit_min) {
                trigger_death(false);
                return;
            } else if (w->width > 199) {
                s_player_angle_q8 = s_player_last_angle_q8;
                cur_side = angle_to_side(s_player_angle_q8 >> 8, s_sides);
                /* Exact binary re-check in reverted sector across all walls */
                for (int j = 0; j < MAX_WALLS; j++) {
                    const Wall *w2 = &g_walls[j];
                    if (w2->active && w2->side == cur_side && w2->dist <= 150 && w2->dist >= hit_min) {
                        trigger_death(false);
                        return;
                    }
                }
            }
        }
    }

    if (frozen) return;

    /* Exact binary wall movement & tail trimming (0x471afc..0x471bd6) */
    for (int i = 0; i < MAX_WALLS; i++) {
        Wall *w = &g_walls[i];
        if (!w->active) continue;

        s32 d = w->dist - s_wall_speed_raw;
        if (d > 0) {
            w->dist = d;
        } else {
            w->dist = 0;
            if (w->side >= 20) {
                if (w->side == 20 && s_sides > 4 && s_morph_state == 0) {
                    s_morph_state = 1;
                    s_morph_cooldown = 20;
                    waves_on_sentinel(20);
                    waves_set_sides(s_sides);
                } else if (w->side == 21 && s_sides < 6 && s_morph_state == 0) {
                    s_morph_state = 2;
                    s_morph_cooldown = 20;
                    waves_on_sentinel(21);
                    waves_set_sides(s_sides);
                } else if (w->side == 22) {
                    /* Exact binary (0x471d21): lane 22 writes game+0x53e0 = s_zoom_state = 1 (NOT spinburst!) */
                    s_zoom_state = 1;
                    waves_on_sentinel(22);
                } else {
                    waves_on_sentinel(w->side);
                    s_sides = waves_get_sides();
                }
                w->active = 0;
            } else {
                w->width -= s_wall_speed_raw;
                if (w->width <= 0) {
                    w->active = 0;
                }
            }
        }
    }
}

/* Exact Secret Ending update (VBlank-locked timing so zero desync from music5!) */
static void update_ending(u16 keys_held, u16 keys_down) {
    /* Secret Ending Finale (t > 167,999 ms -> expanding white hexagon + CONGRATULATIONS / GAME COMPLETE) */
    if (s_ending_finale_state > 0) {
        s_ending_finale_timer++;
        s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 + 182); /* slow +0.5 deg/f */
        seek_tilt_y(0);
        null_otis_rotate_tick();
        if (s_ending_finale_state == 1) {
            /* Exact binary expansion 40 -> 320 at +20/frame (14 frames) */
            s_center_r += 20;
            if (s_center_r >= 200 && s_ending_finale_timer == 8) {
                audio_play_sfx_priority(SFX_WONDERFUL, 1);
            }
            if (s_center_r >= GAMEOVER_INNER_R) {
                s_center_r = GAMEOVER_INNER_R;
                s_ending_finale_state = 2;
                s_win_lockout_timer = 0;
                s_input_lock = true;
            }
        } else {
            if (s_win_lockout_timer < 60) s_win_lockout_timer++;
            if (s_win_lockout_timer >= 60 && (keys_down & (KEY_A | KEY_START))) {
                audio_stop_music();
                audio_play_sfx_priority(SFX_RANKUP, 0);
                s_state = STATE_TITLE;
                s_title_overlay = 2; /* Jump straight to Credits Page 1/4 like original! */
                s_credits_page = 0;
                s_flashlight_timer = 5;
                s_center_r = BASE_INNER_R;
                s_win_flag = 0;
                s_input_lock = true;
            }
        }
        if (s_flashlight_timer > 0) pal_apply_flashlight();
        else pal_apply_cur();
        return;
    }

    /* Ending is UNSKIPPABLE (0x4716b1): Left/Right only gently tilt player_lean */
    if (keys_held & (KEY_LEFT | KEY_L)) {
        if (s_player_lean > -10) s_player_lean--;
    } else if (keys_held & (KEY_RIGHT | KEY_R)) {
        if (s_player_lean < 10) s_player_lean++;
    } else {
        if (s_player_lean > 0) s_player_lean--;
        else if (s_player_lean < 0) s_player_lean++;
    }

    /* Shrink initial center_r (200 -> 40 at -20/f over 8 frames) */
    if (s_center_r > BASE_INNER_R) {
        s_center_r -= 20;
        if (s_center_r < BASE_INNER_R) s_center_r = BASE_INNER_R;
    }

    /* Exact hardware VBlank clock (59.7275 Hz -> 16.7427 ms/frame = * 17145 >> 10) -> ZERO desync! */
    u32 vbl = g_irq_vblank_count - s_ending_start_vblank;
    u32 ms = (vbl * 17145u) >> 10;
    s_ending_ms = ms;

    /* Exact 60Hz beat pulse from song 5 envelope! */
    update_beat_pulse(0, false);

    /* Advance morph machine (no wall freeze in ending) */
    if (s_morph_state == 1) {
        s_side_shrink_q8 += 26;
        if (s_side_shrink_q8 >= 256) {
            s_side_shrink_q8 = 0;
            if (s_sides > 4) s_sides--;
            waves_set_sides(s_sides);
            s_morph_state = 0;
        }
    } else if (s_morph_state == 4 || s_morph_state == 5) {
        update_morph_machine();
    }

    if (s_ending_wait > 0) {
        s_ending_wait--;
    } else {
        switch (s_ending_phase) {
            case 0:
                s_wall_speed_raw = 0;
                s_ending_phase = 1;
                break;
            case 1:
                s_wall_speed_raw++;
                if (s_wall_speed_raw < 5) {
                    s_ending_wait = 5;
                } else {
                    s_wall_speed_raw = 5;
                    s_ending_phase = 2;
                }
                break;
            case 2:
                if (ms >= 24500u) {
                    s_wall_speed_raw = 20;
                    s_rot_mode = 1;
                    s_spinburst_state = 1;
                    pal_change(9);  /* Hyper Hexagonest gray */
                    s_ending_phase = 3;
                }
                break;
            case 3:
                if (s_spinburst_state == 0) s_ending_phase = 4;
                break;
            case 4:
                if (ms >= 35500u) {
                    s_wall_speed_raw = 35;
                    s_rot_mode = 2;
                    s_spinburst_state = 1;
                    pal_change(10); /* Hexagonest green */
                    s_ending_phase = 5;
                }
                break;
            case 5: {
                if (ms >= 46500u) {
                    s_wall_speed_raw = 35;
                    s_rot_mode = 3;
                    s_spinburst_state = 1;
                    pal_change(7);  /* Inverted Cyan<->Pink Hyper Hexagoner */
                    s_ending_otis_mode = 1;
                    s_ending_phase = 6;
                } else if (ms >= 37000u && pal_get_changepal_state() == 0) {
                    static const u8 strobe[10] = { 11, 12, 13, 14, 15, 10, 11, 12, 13, 14 };
                    u32 idx = (ms - 37000u) / 1000u;
                    if (idx > 9u) idx = 9u;
                    if (pal_get_current() != strobe[idx]) pal_change(strobe[idx]);
                }
                break;
            }
            case 6:
                if (ms >= 57600u) {
                    s_wall_speed_raw = 45;
                    s_rot_mode = 4;
                    s_spinburst_state = 1;
                    pal_change(6);  /* Hyper Hexagoner white/cyan/pink */
                    s_ending_phase = 7;
                }
                break;
            case 7:
                if (ms >= 68600u) {
                    s_wall_speed_raw = 45;
                    s_rot_mode = 3;
                    s_spinburst_state = 1;
                    pal_change(5);  /* Hexagoner orange<->green on black */
                    s_ending_phase = 8;
                }
                break;
            case 8:
                if (ms >= 96200u) {
                    s_wall_speed_raw = 45;
                    s_rot_mode = 5;
                    s_spinburst_state = 1;
                    pal_change(1);  /* Purple<->Orange */
                    s_ending_otis_mode = 2;
                    s_ending_phase = 9;
                }
                break;
            case 9:
                if (ms >= 107500u) {
                    s_wall_speed_raw = 45;
                    s_rot_mode = 6;
                    s_spinburst_state = 1;
                    pal_change(3);  /* Hyper Hexagon teal<->blue */
                    s_morph_state = 1;    /* 6 -> 5 smooth morph! */
                    s_ending_phase = 10;
                }
                break;
            case 10:
                if (ms >= 114000u) {
                    s_morph_state = 1;    /* 5 -> 4 smooth morph! */
                    s_ending_phase = 11;
                }
                break;
            case 11:
                if (ms >= 118000u) {
                    s_morph_state = 4;    /* 4 -> 5 smooth morph! */
                    s_wall_speed_raw = 30;
                    s_rot_mode = 5;
                    s_spinburst_state = 1;
                    s_sway_state = 1 + rng_range(2);
                    pal_change(0);        /* Hexagon red<->yellow */
                    s_ending_phase = 101;
                }
                break;
            case 101:
                if (ms >= 129500u) {
                    s_morph_state = 4;    /* 5 -> 6 smooth morph! */
                    s_ending_phase = 12;
                }
                break;
            case 12:
                if (ms >= 140000u) {
                    s_wall_speed_raw = 20;
                    s_rot_mode = 2;
                    s_spinburst_state = 1;
                    pal_change(200);      /* Yellow->Red on dark bg */
                    s_ending_otis_mode = 0;
                    s_ending_phase = 13;
                }
                break;
            case 13:
                if (ms >= 151300u) {
                    s_wall_speed_raw = 40;
                    s_rot_mode = 8;       /* Snap back upright 30 deg */
                    s_spinburst_state = 1;
                    pal_change(30);       /* Pure black & white concentric finale */
                    waves_clear_all();
                    s_ending_phase = 14;
                }
                break;
            case 14:
                if (ms >= 163500u) {
                    audio_stop_music();
                    s_ending_phase = 15;
                }
                break;
            case 15:
                if (ms >= 168000u) {
                    waves_clear_all();
                    s_sides = 6;
                    s_world_angle_q8 = (43 << 8);
                    s_flashlight_timer = 5;
                    s_ending_finale_state = 1;
                    s_ending_finale_timer = 0;
                    s_win_flag = 2;
                    pal_set(30, true);
                    audio_play_sfx_priority(SFX_DIE, 0);
                    pal_apply_flashlight();
                    return;
                }
                break;
            default:
                break;
        }
    }

    /* Exact ending camera tilt & otisrotate per phase */
    if (s_ending_otis_mode == 1) {
        seek_tilt_y(20);
        otis_rotate_tick();
    } else if (s_ending_otis_mode == 2) {
        seek_tilt_y(30);
        null_otis_rotate_tick();
    } else {
        seek_tilt_y(0);
        null_otis_rotate_tick();
    }

    /* Spawn & advance real waves from waves.c (with exact tail trimming!) */
    waves_update_ending(ms, s_sides, s_morph_state, s_wall_speed_raw);
    for (int i = 0; i < MAX_WALLS; i++) {
        Wall *w = &g_walls[i];
        if (!w->active) continue;
        s32 d = w->dist - s_wall_speed_raw;
        if (d > 0) {
            w->dist = d;
        } else {
            w->dist = 0;
            w->width -= s_wall_speed_raw;
            if (w->width <= 0) w->active = 0;
        }
    }

    /* Rotation + spinburst */
    update_rotation_and_camera(2, true);

    pal_tick();
    if (s_flashlight_timer > 0) pal_apply_flashlight();
}

void game_update(u16 keys_held, u16 keys_down) {
    s_frame_counter++;
    rng_next();

    /* helpclass::updateglow: oscillates 2..62 at +/-2/frame */
    s_glow += s_glow_dir;
    if (s_glow >= 62) { s_glow = 62; s_glow_dir = -2; }
    else if (s_glow <= 2) { s_glow = 2; s_glow_dir = 2; }

    /* Ignore buttons still held from before a death/state change until ALL are released */
    if (s_input_lock) {
        if ((keys_held & (KEY_A | KEY_B | KEY_START | KEY_L | KEY_R | KEY_LEFT | KEY_RIGHT)) == 0) {
            s_input_lock = false;
        }
        keys_down = 0;
    }

    /* Quick 100% save unlock combo in menus/credits: SELECT + L + R
     * Plays BOTH death sound (ch 0) AND wonderful voice (ch 1)! */
    if ((s_state == STATE_TITLE || s_state == STATE_SELECT) &&
        (keys_held & KEY_SELECT) && (keys_held & KEY_L) && (keys_held & KEY_R) &&
        !g_save.save_100_active) {
        sram_apply_100_percent();
        s_flashlight_timer = 5;
        s_input_lock = true;
        keys_down = 0;
        audio_play_sfx_priority(SFX_DIE, 0);
        audio_play_sfx_priority(SFX_WONDERFUL, 1);
    }

    if (s_flashlight_timer > 0) s_flashlight_timer--;
    if (s_levelup_banner_timer > 0) s_levelup_banner_timer--;
    if (s_new_record_banner_timer > 0) s_new_record_banner_timer--;
    if (s_hud_slide_anim > 0) { s_hud_slide_anim -= 3; if (s_hud_slide_anim < 0) s_hud_slide_anim = 0; }
    if (s_btn_left_press > 0) s_btn_left_press--;
    if (s_btn_right_press > 0) s_btn_right_press--;
    if (s_select_enter_slide > 0) s_select_enter_slide = (s_select_enter_slide * 2) / 3;
    if (s_gameover_slide > 0 && s_state == STATE_GAMEOVER) s_gameover_slide--;

    switch (s_state) {
        case STATE_TITLE: {
            /* Slow sweeping diagonal planes (~10s per 60deg wedge) matching title_menu.mp4 */
            s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 + 36);
            if (s_flashlight_timer > 0) {
                pal_apply_flashlight();
            } else if (s_title_overlay == 3 && s_opt_delete_confirm) {
                pal_apply_warning_red(); /* Exact PAL 101 red warning ONLY on Clear Records confirm! */
            } else {
                pal_apply_title_gray();
            }

            if (s_title_overlay == 1) {
                /* Local Leaderboard: LEFT/RIGHT/L/R switch stage */
                if (keys_down & (KEY_LEFT | KEY_L)) {
                    s_scores_stage = (s_scores_stage + STAGE_COUNT - 1) % STAGE_COUNT;
                    s_btn_left_press = 8;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & (KEY_RIGHT | KEY_R)) {
                    s_scores_stage = (s_scores_stage + 1) % STAGE_COUNT;
                    s_btn_right_press = 8;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & (KEY_B | KEY_START)) {
                    s_title_overlay = 0;
                    if (s_scores_return_select) {
                        s_scores_return_select = 0;
                        s_state = STATE_SELECT;
                    }
                    s_input_lock = true;
                    audio_play_sfx_priority(SFX_RANKUP, 1);
                }
                break;
            }

            if (s_title_overlay == 2) {
                /* Exact PC Credits: 3 pages (1/3..3/3) when locked, 4 pages (1/4..4/4) when unlocked! */
                int total_pages = all_levels_unlocked() ? 4 : 3;
                if (s_credits_page >= total_pages) s_credits_page = total_pages - 1;

                if (keys_down & (KEY_LEFT | KEY_L)) {
                    s_credits_page = (s_credits_page + total_pages - 1) % total_pages;
                    s_btn_left_press = 8;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & (KEY_RIGHT | KEY_R)) {
                    s_credits_page = (s_credits_page + 1) % total_pages;
                    s_btn_right_press = 8;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & (KEY_A | KEY_START)) {
                    if (total_pages == 4 && s_credits_page == 3) {
                        s_title_overlay = 0;
                        start_ending_sequence();
                    }
                } else if (keys_down & KEY_B) {
                    s_title_overlay = 0;
                    s_input_lock = true;
                    audio_play_sfx_priority(SFX_RANKUP, 1);
                }
                break;
            }

            if (s_title_overlay == 3) {
                /* OPTIONS menu: A/B reverse, music vol, sfx vol, delete records */
                if (keys_down & KEY_UP) {
                    s_opt_cursor = (s_opt_cursor + OPT_COUNT - 1) % OPT_COUNT;
                    s_opt_delete_confirm = 0;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & KEY_DOWN) {
                    s_opt_cursor = (s_opt_cursor + 1) % OPT_COUNT;
                    s_opt_delete_confirm = 0;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & (KEY_LEFT | KEY_L)) {
                    if (s_opt_cursor == OPT_CONTROLS) {
                        g_save.reverse_ab ^= 1;
                        sram_save();
                        audio_play_sfx_priority(SFX_MENUSELECT, 1);
                    } else if (s_opt_cursor == OPT_MUSIC && g_save.music_vol > 0) {
                        g_save.music_vol--;
                        audio_set_music_volume(g_save.music_vol);
                        sram_save();
                        audio_play_sfx_priority(SFX_MENUSELECT, 1);
                    } else if (s_opt_cursor == OPT_SFX && g_save.sfx_vol > 0) {
                        g_save.sfx_vol--;
                        audio_set_sfx_volume(g_save.sfx_vol);
                        sram_save();
                        audio_play_sfx_priority(SFX_MENUSELECT, 1);
                    }
                } else if (keys_down & (KEY_RIGHT | KEY_R)) {
                    if (s_opt_cursor == OPT_CONTROLS) {
                        g_save.reverse_ab ^= 1;
                        sram_save();
                        audio_play_sfx_priority(SFX_MENUSELECT, 1);
                    } else if (s_opt_cursor == OPT_MUSIC && g_save.music_vol < 10) {
                        g_save.music_vol++;
                        audio_set_music_volume(g_save.music_vol);
                        sram_save();
                        audio_play_sfx_priority(SFX_MENUSELECT, 1);
                    } else if (s_opt_cursor == OPT_SFX && g_save.sfx_vol < 10) {
                        g_save.sfx_vol++;
                        audio_set_sfx_volume(g_save.sfx_vol);
                        sram_save();
                        audio_play_sfx_priority(SFX_MENUSELECT, 1);
                    }
                } else if (keys_down & (KEY_A | KEY_START)) {
                    if (s_opt_cursor == OPT_CONTROLS) {
                        g_save.reverse_ab ^= 1;
                        sram_save();
                        audio_play_sfx_priority(SFX_MENUSELECT, 1);
                    } else if (s_opt_cursor == OPT_DELETE) {
                        if (s_opt_delete_confirm == 0) {
                            s_opt_delete_confirm = 1;
                            audio_play_sfx_priority(SFX_MENUSELECT, 1);
                        } else {
                            u8 rev = g_save.reverse_ab, mv = g_save.music_vol, sv = g_save.sfx_vol;
                            sram_reset();
                            g_save.reverse_ab = rev;
                            g_save.music_vol = mv;
                            g_save.sfx_vol = sv;
                            sram_save();
                            s_opt_delete_confirm = 0;
                            s_flashlight_timer = 5;
                            audio_play_sfx_priority(SFX_DIE, 0);
                        }
                    }
                } else if (keys_down & KEY_B) {
                    if (s_opt_delete_confirm) {
                        s_opt_delete_confirm = 0;
                    } else {
                        s_title_overlay = 0;
                        s_input_lock = true;
                    }
                    audio_play_sfx_priority(SFX_RANKUP, 1);
                }
                break;
            }

            if (keys_down & (KEY_LEFT | KEY_L | KEY_UP)) {
                s_title_cursor = (s_title_cursor + TITLE_ITEM_COUNT - 1) % TITLE_ITEM_COUNT;
                s_btn_left_press = 9;
                audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
            } else if (keys_down & (KEY_RIGHT | KEY_R | KEY_DOWN)) {
                s_title_cursor = (s_title_cursor + 1) % TITLE_ITEM_COUNT;
                s_btn_right_press = 9;
                audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
            } else if (keys_down & (KEY_START | KEY_A)) {
                audio_play_sfx_priority(SFX_MENUSELECT, 1);
                if (s_title_cursor == TITLE_ITEM_START) {
                    s_state = STATE_SELECT;
                    s_flashlight_timer = 5;
                    s_select_enter_slide = 24;
                    s_select_switch_timer = 0;
                    s_select_switch_dir = 0;
                    s_select_pal_timer = 0;
                    s_world_angle_q8 = 0;
                    s_player_lean = 0;
                    s_center_r = BASE_INNER_R;
                    s_beat_pulse = 60;
                    s_tilt_y = 45;
                    s_otis_angle = 0;
                    s_sway_angle = 0;
                    s_zoom_z_offset = 0;
                    if (stage_is_unlocked(s_stage)) pal_set(pal_stage_start_id(s_stage), true);
                    else pal_apply_title_gray();
                    s_input_lock = true;
                } else if (s_title_cursor == TITLE_ITEM_SCORES) {
                    s_scores_stage = s_stage;
                    s_title_overlay = 1;
                } else if (s_title_cursor == TITLE_ITEM_OPTIONS) {
                    s_opt_cursor = 0;
                    s_opt_delete_confirm = 0;
                    s_title_overlay = 3;
                } else {
                    s_credits_page = 0;
                    s_title_overlay = 2;
                }
            }
            break;
        }

        case STATE_SELECT: {
            /* Exact binary Stage Select: seekangle(45) x2, center_r shrinks -20/f -> 40, beat_pulse = 60 */
            seek_tilt_y(45);
            seek_tilt_y(45);
            null_otis_rotate_tick();
            if (s_center_r > BASE_INNER_R) {
                s_center_r -= 20;
                if (s_center_r < BASE_INNER_R) s_center_r = BASE_INNER_R;
            }
            update_beat_pulse(0, true);

            /* Exact Stage Select 10-frame linear +/-60 deg spin (0x46d8d3):
             * RIGHT (+1) rotates CCW (-6 deg/f) so next stage spins in from the right;
             * LEFT  (-1) rotates CW  (+6 deg/f) so prev stage spins in from the left! */
            if (s_select_switch_timer > 0) {
                s_select_switch_timer--;
                s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 - s_select_switch_dir * 2185);
                s_player_lean = iclamp(s_player_lean + s_select_switch_dir, -10, 10);
                if (s_select_switch_timer == 0) {
                    if (s_select_switch_dir < 0) {
                        s_stage = (s_stage + STAGE_COUNT - 1) % STAGE_COUNT;
                    } else {
                        s_stage = (s_stage + 1) % STAGE_COUNT;
                    }
                    s_world_angle_q8 = 0;
                    s_select_switch_dir = 0;
                    s_select_pal_timer = 0;
                    if (stage_is_unlocked(s_stage)) pal_set(pal_stage_start_id(s_stage), true);
                    else pal_apply_title_gray();
                }
            } else {
                if (s_player_lean > 0) s_player_lean--;
                else if (s_player_lean < 0) s_player_lean++;
                s_world_angle_q8 = 0;

                if ((keys_down & KEY_L) && !(keys_held & KEY_SELECT)) {
                    s_scores_stage = s_stage;
                    s_scores_return_select = 1;
                    s_title_overlay = 1;
                    s_state = STATE_TITLE;
                    audio_play_sfx_priority(SFX_RANKUP, 1);
                    break;
                } else if (keys_down & KEY_LEFT) {
                    s_select_switch_timer = 10;
                    s_select_switch_dir = -1;
                    s_btn_left_press = 10;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & KEY_RIGHT) {
                    s_select_switch_timer = 10;
                    s_select_switch_dir = 1;
                    s_btn_right_press = 10;
                    audio_play_sfx_priority(SFX_MENUCHOOSE, 1);
                } else if (keys_down & (KEY_START | KEY_A)) {
                    if (stage_is_unlocked(s_stage)) {
                        s_state = STATE_PLAYING;
                        reset_round(false);
                        break;
                    }
                    /* Exact binary behavior: confirming a LOCKED stage is completely silent! */
                } else if (keys_down & KEY_B) {
                    audio_play_sfx_priority(SFX_RANKUP, 1);
                    s_state = STATE_TITLE;
                    s_flashlight_timer = 5;
                    s_input_lock = true;
                    audio_stop_music();
                    break;
                }
            }

            if (s_flashlight_timer > 0) {
                pal_apply_flashlight();
            } else if (!stage_is_unlocked(s_stage)) {
                pal_apply_title_gray();
            } else {
                /* Live binary palette animation on Stage Select (including Hexagonest 120f rainbow!) */
                s_select_pal_timer++;
                if (s_stage == STAGE_HEXAGONEST && (s_select_pal_timer % 120) == 0 && pal_get_changepal_state() == 0) {
                    int cur = pal_get_current();
                    if (cur >= 10 && cur <= 15) pal_change(10 + ((cur - 9) % 6));
                }
                pal_tick();
            }
            break;
        }

        case STATE_PLAYING: {
            if (s_void_escape_state <= 1) {
                s_survive_frames++;
                s_stage_timer++;
            }

            /* Exact binary start zoom-in: center_r shrinks 320 -> 40 at -20/frame! */
            if (s_center_r > BASE_INNER_R) {
                s_center_r -= 20;
                if (s_center_r < BASE_INNER_R) s_center_r = BASE_INNER_R;
            }

            /* START stops the game by killing you (exact ESC-suicide behavior: suppresses gameover.ogg) */
            if (keys_down & KEY_START) {
                trigger_death(true);
                return;
            }

            s_player_last_angle_q8 = s_player_angle_q8;
            s32 p_speed = (s_active_base_stage == 2) ? SPEED_9DEG_Q8 : SPEED_7DEG_Q8;

            /* Move with LEFT/RIGHT, L/R shoulders, AND B/A (respecting reverse_ab option!)
             * Uses Last-Input-Priority SOCD so overlapping L/R or B/A presses NEVER freeze! */
            u16 left_mask  = (u16)(KEY_LEFT  | KEY_L | (g_save.reverse_ab ? KEY_A : KEY_B));
            u16 right_mask = (u16)(KEY_RIGHT | KEY_R | (g_save.reverse_ab ? KEY_B : KEY_A));
            bool l_held = (keys_held & left_mask) != 0;
            bool r_held = (keys_held & right_mask) != 0;
            if (keys_down & left_mask)  s_last_move_dir = -1;
            if (keys_down & right_mask) s_last_move_dir =  1;
            int dir = 0;
            if (l_held && r_held) dir = s_last_move_dir;
            else if (l_held)      dir = -1;
            else if (r_held)      dir =  1;
            if (dir != 0) {
                s_player_angle_q8 = wrap_angle_q8(s_player_angle_q8 + dir * p_speed);
                s_player_lean = iclamp(s_player_lean + dir, -10, 10);
            } else {
                if (s_player_lean > 0) s_player_lean--;
                else if (s_player_lean < 0) s_player_lean++;
            }

            /* Exact 60Hz music beat pulse from .rodata envelope! */
            update_beat_pulse(s_active_base_stage, false);

            /* Exact binary stage escalation & Hyper milestones (0x471a98..0x471af7, 0x472c82):
             * s_stage_timer starts at 0 (Normal) or 3600 (Hyper); on escalation > 10800 (180s),
             * s_stage_timer -= 7200 (becomes 3600 = Hyper next stage!) so it NEVER cascades! */
            {
                int curp = pal_get_current();
                int cpst = pal_get_changepal_state();
                if (s_active_base_stage == 0) {
                    if (s_stage_timer > 10800u) {
                        /* Exact gameclass::changetostage(1) @ 0x440f40..0x44109f */
                        s_stage_timer -= 7200u; /* 180s -> 60s = Hyper Hexagoner (white flash + snap!) */
                        s_active_base_stage = 1;
                        s_stage_escalated = true;
                        s_sides = 6;
                        s_side_shrink_q8 = 0;
                        s_morph_state = 0;
                        s_morph_cooldown = 0;
                        s_spinburst_state = 0;
                        s_spinburst_t = 0;
                        waves_escalate_to_hyper(1);
                        s_rot_mode = waves_get_rot_mode();
                        s_wall_speed_raw = 33;
                        s_lane_swap = true;
                        s_flashlight_timer = 5;
                        pal_set(6, true);
                        audio_play_music(2, 0, true);
                        audio_play_sfx_priority(SFX_AWESOME, 0);
                        audio_play_sfx_priority(SFX_START, 1);
                    } else if (s_stage_timer > 7200u && curp == 3 && cpst == 0) {
                        pal_change(1);
                        s_zoom_state = 1;
                    } else if (s_stage_timer > 3600u && curp == 0 && cpst == 0) {
                        pal_change(3);
                        s_zoom_state = 1;
                    }
                } else if (s_active_base_stage == 1) {
                    if (s_stage_timer > 10800u) {
                        /* Exact gameclass::changetostage(0) @ 0x440dc0..0x440f35 */
                        s_stage_timer -= 7200u; /* 180s -> 60s = Hyper Hexagonest (white flash + snap!) */
                        s_active_base_stage = 2;
                        s_stage_escalated = true;
                        s_sides = 6;
                        s_side_shrink_q8 = 0;
                        s_morph_state = 0;
                        s_morph_cooldown = 0;
                        s_spinburst_state = 0;
                        s_spinburst_t = 0;
                        waves_escalate_to_hyper(2);
                        s_rot_mode = waves_get_rot_mode();
                        s_wall_speed_raw = 40;
                        s_lane_swap = true;
                        s_flashlight_timer = 5;
                        pal_set(9, true);
                        audio_play_music(3, 0, true);
                        audio_play_sfx_priority(SFX_AWESOME, 0);
                        audio_play_sfx_priority(SFX_START, 1);
                    } else if (s_stage_timer > 7200u && curp == 6 && cpst == 0) {
                        pal_change(7);
                    } else if (s_stage_timer > 3600u && curp == 5 && cpst == 0) {
                        pal_change(6);
                    }
                } else {
                    if (s_stage_timer > 7200u && !s_void_triggered && curp != 30 && cpst == 0) {
                        enter_void(false);
                    } else if (s_stage_timer > 3600u && !s_void_triggered && s_void_escape_state <= 1 &&
                               curp >= 10 && curp <= 15 && cpst == 0) {
                        pal_change(9);
                        s_zoom_state = 1; /* Exact binary 0x473153 (superhex+0x53f8 = game+0x53e0) */
                    } else if (s_stage_timer < 3600u && !s_void_triggered && s_void_escape_state == 0 &&
                               s_survive_frames > 0 && (s_survive_frames % 120u) == 0 && cpst == 0) {
                        if (curp >= 10 && curp <= 15) {
                            pal_change(10 + ((curp - 9) % 6));
                        }
                    }
                }
            }

            update_rotation_and_camera(s_active_base_stage, true);
            update_walls_and_collision();

            if (s_state == STATE_PLAYING && s_void_escape_state <= 1) {
                /* Exact mid-run NEW RECORD double-chime (excellent.ogg + start.ogg) + 45f banner */
                if (!s_new_best_chime && g_save.best_frames[s_stage] > 0 &&
                    s_survive_frames > g_save.best_frames[s_stage]) {
                    s_new_best_chime = true;
                    s_new_record_banner_timer = 45;
                    audio_play_sfx_priority(SFX_EXCELLENT, 0);
                    audio_play_sfx_priority(SFX_START, 1);
                }
                int rank = get_rank_for_frames(s_survive_frames);
                if (rank > s_last_rank) {
                    s_last_rank = rank;
                    if (rank > s_stage_best_rank) {
                        s_stage_best_rank = rank;
                        s_levelup_banner_timer = 90; /* exact 90f LEVEL UP banner */
                        s_hud_slide_anim = 30;
                    }
                    if (s_stage_best_rank <= 4) {
                        s_bar_start = s_rank_frames[rank];
                        s_bar_end = s_rank_next_threshold[rank];
                    }
                    s_beat_pulse = 25;
                    audio_play_sfx_priority(SFX_RANKUP, 0);
                    audio_play_sfx_priority(s_rank_sfx[rank], 1);
                    if (rank == 5 && !s_won_60s) {
                        trigger_win();
                    }
                } else if (!s_rank6_triggered && s_survive_frames >= 7200u && s_last_rank == 5) {
                    /* Exact Rank-Up 6 / 120s milestone (0x473b07..0x473b52): rankup + awesome! */
                    s_rank6_triggered = true;
                    if (s_stage_best_rank <= 4) {
                        s_levelup_banner_timer = 90;
                        s_hud_slide_anim = 30;
                    }
                    s_beat_pulse = 25;
                    audio_play_sfx_priority(SFX_RANKUP, 0);
                    audio_play_sfx_priority(SFX_AWESOME, 1);
                }
            }

            pal_tick();
            if (s_flashlight_timer > 0) {
                pal_apply_flashlight();
            }
            break;
        }

        case STATE_DYING: {
            s_death_timer++;
            s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 + 182);
            update_sway_zoom_spinburst();
            if (s_beat_pulse > 0) s_beat_pulse--;

            /* Exact timing from binary disassembly:
             * t=1..5:   pure white flashlight(), walls frozen
             * t=10:     gameover.ogg on ch 1 (suppressed on START suicide or win_flag > 0)
             * t=1..59:  1-second pause (walls frozen, center_r stays 40, HUD stays visible)
             * t>=40:    seek_tilt_y(0) + null_otis_rotate_tick()
             * t=60..73: center_r expands 40 -> 320 (+20/f, 14f), walls fly outward (+200/f!),
             *           in-game HUD slides smoothly off-screen as camera zooms!
             * t=68:     if win_flag==3 launch secretending(); else if win_flag>0 play wonderful.ogg
             * t=73:     enter STATE_GAMEOVER & slide UI in over 10 frames! */
            if (s_death_timer == 10 && !s_death_is_suicide && s_win_flag == 0) {
                audio_play_sfx_priority(SFX_GAMEOVER, 1);
            }
            if (s_death_timer >= 40) {
                seek_tilt_y(0);
                null_otis_rotate_tick();
                if (s_sway_angle > 0) s_sway_angle--;
                else if (s_sway_angle < 0) s_sway_angle++;
            }
            if (s_death_timer >= 60) {
                s_center_r += 20;
                if (s_center_r > GAMEOVER_INNER_R) s_center_r = GAMEOVER_INNER_R;

                /* Exact binary wall flyout: 5.0 * 40.0 = +200 raw units/frame! */
                for (int i = 0; i < MAX_WALLS; i++) {
                    if (g_walls[i].active && g_walls[i].side < 20) {
                        g_walls[i].dist += 200;
                        if (g_walls[i].dist > 3400) g_walls[i].active = 0;
                    }
                }
            }
            if (s_death_timer == 68) {
                if (s_win_flag == 3) {
                    start_ending_sequence();
                    break;
                } else if (s_win_flag > 0) {
                    audio_play_sfx_priority(SFX_WONDERFUL, 1);
                }
            }
            if (s_death_timer >= 73) {
                s_center_r = GAMEOVER_INNER_R;
                s_state = STATE_GAMEOVER;
                s_gameover_slide = 10;
                audio_stop_music();
                if (s_sides < 6 && s_morph_state == 0) {
                    s_morph_state = 4;
                }
                if (keys_held & (KEY_A | KEY_B | KEY_START | KEY_L | KEY_R)) {
                    s_input_lock = true;
                }
                break;
            }

            /* Fresh B press (after releasing gameplay keys & past 15f grace) exits to Stage Select */
            if (s_death_timer >= 15 && s_win_flag == 0 && (keys_down & KEY_B)) {
                audio_stop_music();
                s_state = STATE_SELECT;
                s_flashlight_timer = 5;
                s_sides = 6;
                waves_set_sides(6);
                s_side_shrink_q8 = 0;
                s_morph_state = 0;
                s_world_angle_q8 = 0;
                s_player_lean = 0;
                s_select_switch_timer = 0;
                s_select_enter_slide = 16;
                s_select_pal_timer = 0;
                s_zoom_state = 0;
                s_zoom_z_offset = 0;
                s_input_lock = true;
                if (stage_is_unlocked(s_stage)) pal_set(pal_stage_start_id(s_stage), true);
                else pal_apply_title_gray();
                audio_play_sfx_priority(SFX_RANKUP, 1);
                break;
            }

            if (s_flashlight_timer > 0) {
                pal_apply_flashlight();
            } else {
                /* Exact binary death glow: pal_t = 255 - help.glow */
                pal_apply_with_t(255 - s_glow);
            }
            break;
        }

        case STATE_GAMEOVER: {
            /* Gentle +1 deg/f spin; smoothly recover 4/5 -> 6 sides if needed */
            s_world_angle_q8 = wrap_angle_q8(s_world_angle_q8 + 364);
            if (s_sides < 6 && s_morph_state == 0) s_morph_state = 4;
            if (s_morph_state == 4 || s_morph_state == 5) update_morph_machine();
            seek_tilt_y(0);
            null_otis_rotate_tick();
            if (s_beat_pulse > 0) s_beat_pulse--;

            pal_apply_with_t(255 - s_glow);

            /* Exact celebration lockout & confirm (0x46d350 -> 0x46d9f0 / 0x46df68):
             * When win_flag > 0, wait 60f (1.0s), then A/START returns to Stage Select
             * (never retries or opens High Scores from the celebration screen!). */
            if (s_win_flag > 0) {
                if (s_win_lockout_timer < 60) {
                    s_win_lockout_timer++;
                } else if (keys_down & (KEY_START | KEY_A)) {
                    int prev_win = s_win_flag;
                    s_win_flag = 0;
                    s_win_lockout_timer = 0;
                    if (prev_win == 1 && !g_stages[s_stage].is_hyper && (s_stage + 3) < STAGE_COUNT) {
                        s_stage += 3; /* Focus newly unlocked Hyper stage (lastunlocked) */
                    }
                    audio_stop_music();
                    s_state = STATE_SELECT;
                    s_flashlight_timer = 5;
                    s_sides = 6;
                    waves_set_sides(6);
                    s_side_shrink_q8 = 0;
                    s_morph_state = 0;
                    s_world_angle_q8 = 0;
                    s_player_lean = 0;
                    s_select_switch_timer = 0;
                    s_select_enter_slide = 16;
                    s_select_pal_timer = 0;
                    s_zoom_state = 0;
                    s_zoom_z_offset = 0;
                    s_input_lock = true;
                    if (stage_is_unlocked(s_stage)) pal_set(pal_stage_start_id(s_stage), true);
                    else pal_apply_title_gray();
                    audio_play_sfx_priority(SFX_RANKUP, 0);
                }
                break;
            }

            if (keys_down & (KEY_START | KEY_A)) {
                s_state = STATE_PLAYING;
                reset_round(true);
            } else if ((keys_down & KEY_L) && !(keys_held & KEY_SELECT)) {
                audio_stop_music();
                s_scores_stage = s_stage;
                s_scores_return_select = 1;
                s_title_overlay = 1;
                s_state = STATE_TITLE;
                s_center_r = BASE_INNER_R;
                s_input_lock = true;
                audio_play_sfx_priority(SFX_RANKUP, 1);
            } else if (keys_down & KEY_B) {
                audio_stop_music();
                s_state = STATE_SELECT;
                s_flashlight_timer = 5;
                s_sides = 6;
                waves_set_sides(6);
                s_side_shrink_q8 = 0;
                s_morph_state = 0;
                s_world_angle_q8 = 0;
                s_player_lean = 0;
                s_select_switch_timer = 0;
                s_select_enter_slide = 16;
                s_select_pal_timer = 0;
                s_zoom_state = 0;
                s_zoom_z_offset = 0;
                s_input_lock = true;
                if (stage_is_unlocked(s_stage)) pal_set(pal_stage_start_id(s_stage), true);
                else pal_apply_title_gray();
                audio_play_sfx_priority(SFX_RANKUP, 1);
            }
            break;
        }

        case STATE_WIN: {
            s_state = STATE_SELECT;
            break;
        }

        case STATE_ENDING: {
            update_ending(keys_held, keys_down);
            break;
        }
    }
}

/* Zero-overdraw 3D-perspective background wedges (uses exact rotated ray directions!) */
static void render_bg_wedges_3d(const Cam3D *cam, int sides, int world_ang_512, s32 step_q8, bool swap_alt) {
    s32 ray_dx[8], ray_dy[8];
    u8 sector_cols[8];

    for (int i = 0; i < sides; i++) {
        int a = (world_ang_512 + ((i * step_q8) >> 8)) & ANGLE_MASK;
        s32 dx = fx_cos(a);
        s32 dy = fx_sin(a);
        /* Exact rotatepointy(-tilt_y) -> rotatepointx(xrot) on ray direction */
        s32 y1 = (dy * cam->cos_ty) >> FX_SHIFT;
        s32 z1 = -((dy * cam->sin_ty) >> FX_SHIFT);
        s32 x2 = (dx * cam->cos_rx + z1 * cam->sin_rx) >> FX_SHIFT;
        ray_dx[i] = x2;
        ray_dy[i] = y1;

        if (sides == 5) {
            if (i == 1 || i == 3) sector_cols[i] = swap_alt ? COL_BG_DARK : COL_BG_LIGHT;
            else if (i == 4)      sector_cols[i] = COL_BG_ALT;
            else                  sector_cols[i] = swap_alt ? COL_BG_LIGHT : COL_BG_DARK;
        } else {
            int odd = (i & 1) ^ (swap_alt ? 1 : 0);
            sector_cols[i] = odd ? COL_BG_LIGHT : COL_BG_DARK;
        }
    }

    fb_fill_radial_wedges(cam->cx, cam->cy, sides, ray_dx, ray_dy, sector_cols);
}

static void render_scene_3d_ex(const Cam3D *cam, int sides, int center_r, int pulse,
                               bool draw_walls, bool draw_player, bool ending_mode, bool swap_alt) {
    int world_ang = (s_world_angle_q8 >> 8) & ANGLE_MASK;
    s32 step_q8 = compute_morph_step_q8(sides);

    render_bg_wedges_3d(cam, sides, world_ang, step_q8, swap_alt);

    /* Precompute per-side 2D plane unit vectors ONCE per frame (0 divisions!) */
    s32 dir_x[8], dir_y[8], dir_xo[8], dir_yo[8];
    for (int i = 0; i < sides; i++) {
        int a = (world_ang + ((i * step_q8) >> 8)) & ANGLE_MASK;
        dir_x[i]  = fx_cos(a);
        dir_y[i]  = fx_sin(a);
        int ao = (a + 1) & ANGLE_MASK; /* +0.7 deg anti-seam overlap */
        dir_xo[i] = fx_cos(ao);
        dir_yo[i] = fx_sin(ao);
    }

    s32 inner_r_q4 = (center_r + pulse) << 4;
    int player_side = angle_to_side(s_player_angle_q8 >> 8, sides);

    /* Pure ARM IWRAM batch wall projection + O(1)-clipped quad rasterization! */
    if (draw_walls) {
        fb_render_walls_3d(cam, g_walls, MAX_WALLS, sides,
                           dir_x, dir_y, dir_xo, dir_yo,
                           inner_r_q4, player_side, ending_mode);
    }

    /* Center polygon: fill interior ONCE then draw `sides` closed border quads on top!
     * Saves ~24,000 cycles on Game Over / Dive-In AND guarantees unbroken outline at every size! */
    Pt2D poly_in[8], poly_out[8];
    s32 border_q4 = (center_r >= 200) ? (14 << 4) : (CENTER_BORDER << 4);
    s32 hole_r_q4 = inner_r_q4 - border_q4;
    if (hole_r_q4 < (8 << 4)) hole_r_q4 = (8 << 4);
    for (int i = 0; i < sides; i++) {
        poly_in[i]  = cam3d_project(cam, (hole_r_q4  * dir_x[i]) >> FX_SHIFT, (hole_r_q4  * dir_y[i]) >> FX_SHIFT);
        poly_out[i] = cam3d_project(cam, (inner_r_q4 * dir_x[i]) >> FX_SHIFT, (inner_r_q4 * dir_y[i]) >> FX_SHIFT);
    }
    fb_draw_poly_ring(poly_in, poly_out, sides, COL_CENTER_BG, COL_WALL, true);

    if (draw_player) {
        /* Exact binary player triangle (orbit = inner_r + 14, tri_r = 8, bank = -4*lean) */
        int pa = (world_ang + (s_player_angle_q8 >> 8)) & ANGLE_MASK;
        s32 pr_q4 = inner_r_q4 + (PLAYER_ORBIT_GAP << 4);
        s32 pcx_q4 = (pr_q4 * fx_cos(pa)) >> FX_SHIFT;
        s32 pcy_q4 = (pr_q4 * fx_sin(pa)) >> FX_SHIFT;

        int bank = deg_to_512(-s_player_lean * 4);
        int a0 = (pa + bank) & ANGLE_MASK;
        int a1 = (a0 + 171) & ANGLE_MASK; /* +120 deg */
        int a2 = (a0 + 341) & ANGLE_MASK; /* +240 deg */
        s32 tr_q4 = PLAYER_TRI_R << 4;

        Pt2D v0 = cam3d_project(cam, pcx_q4 + ((tr_q4 * fx_cos(a0)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a0)) >> FX_SHIFT));
        Pt2D v1 = cam3d_project(cam, pcx_q4 + ((tr_q4 * fx_cos(a1)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a1)) >> FX_SHIFT));
        Pt2D v2 = cam3d_project(cam, pcx_q4 + ((tr_q4 * fx_cos(a2)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a2)) >> FX_SHIFT));
        fb_fill_tri(v0.x, v0.y, v1.x, v1.y, v2.x, v2.y, COL_PLAYER);
    }
}

/* Exact PC button text color rule (verified against all_levels.mp4 & 0x450db9):
 * PAL 9 (Hyper Hexagonest), PAL 30, PAL 7 always use rock-steady BLACK text on
 * COL_PLAYER_ALT tabs/buttons with standard COL_WALL border (never black border, never flicker!). */
static bool pal_uses_dark_btn_text(void) {
    int p = pal_get_current();
    return (p == 9 || p == 30 || p == 7);
}

/* Exact In-Game HUD matching morph-hud-exact-spec.md §2.2 & §2.3 (uses fast non-overlapping fb_fill_htrap!) */
static void draw_hud_corner_boxes(u32 cur_frames, u32 best_frames, int y_off) {
    if (y_off <= -26) return;
    char sec_buf[8], sub_buf[8];
    format_time_split(sec_buf, sub_buf, cur_frames);

    obj_text_set_palbank(0, rgb15(255, 255, 255), rgb15(0, 0, 0)); /* pure white labels */
    obj_text_set_palbank(1, rgb15(215, 215, 215), rgb15(0, 0, 0)); /* exact (215,215,215) digits! */
    obj_text_set_palbank(2, rgb15(164, 164, 164), rgb15(0, 0, 0)); /* blink dim gray */

    /* ---- TOP-LEFT BOX (exact 3-priority binary rules) ---- */
    if (s_levelup_banner_timer > 0) {
        const char *rn = s_rank_names[s_last_rank];
        int rw = fb_text_big_width(rn);
        int bw = rw + 14;
        if (bw < 64) bw = 64;
        fb_fill_htrap(y_off, 25 + y_off, 0, 0, bw + 8, bw, COL_BLACK);
        int blink_bank = ((s_levelup_banner_timer >> 3) & 1) ? 0 : 2;
        if (2 + y_off >= -8) obj_text_small(5, 2 + y_off, "LEVEL UP", blink_bank);
        if (9 + y_off >= -16) obj_text_big(5, 9 + y_off, rn, blink_bank);
    } else if (s_new_record_banner_timer > 0) {
        int rw = fb_text_big_width("NEW RECORD");
        int bw = rw + 14;
        fb_fill_htrap(y_off, 19 + y_off, 0, 0, bw + 7, bw, COL_BLACK);
        int blink_bank = ((s_new_record_banner_timer >> 3) & 1) ? 0 : 2;
        if (2 + y_off >= -16) obj_text_big(5, 2 + y_off, "NEW RECORD", blink_bank);
    } else {
        char left_txt[20];
        u32 p_start = s_bar_start;
        u32 p_end = s_bar_end;

        if (s_stage_best_rank <= 4) {
            const char *rn = s_rank_names[s_last_rank];
            int p = 0;
            while (rn[p] && p < 18) { left_txt[p] = rn[p]; p++; }
            left_txt[p] = '\0';
        } else if (best_frames > 0 && cur_frames >= best_frames) {
            const char *nr = "NEW RECORD";
            int p = 0;
            while (nr[p]) { left_txt[p] = nr[p]; p++; }
            left_txt[p] = '\0';
            p_start = 0;
            p_end = (cur_frames > 0) ? cur_frames : 1;
        } else {
            char bbuf[12];
            format_time(bbuf, best_frames);
            const char *pfx = "BEST: ";
            int p = 0;
            while (pfx[p]) { left_txt[p] = pfx[p]; p++; }
            for (int i = 0; bbuf[i] && p < 18; i++) left_txt[p++] = bbuf[i];
            left_txt[p] = '\0';
            p_start = 0;
            p_end = (best_frames > 0) ? best_frames : 1;
        }

        int tw = fb_text_small_width(left_txt, 1);
        int slide = s_hud_slide_anim >> 1;
        int box_w = tw + 11 + slide;
        fb_fill_htrap(y_off, 14 + y_off, 0, 0, box_w + 7, box_w, COL_BLACK);
        if (1 + y_off >= -8) obj_text_small(5 + slide, 1 + y_off, left_txt, 0);

        /* 2px-tall level progress line right below the text */
        int bar_x0 = 5;
        int bar_w  = (tw > 4) ? tw : 32;
        int fill_w = 0;
        if (cur_frames >= p_end) {
            fill_w = bar_w;
        } else if (cur_frames > p_start && p_end > p_start) {
            fill_w = (int)(((cur_frames - p_start) * (u32)bar_w) / (p_end - p_start));
        }
        fb_fill_rect(bar_x0, 10 + y_off, bar_x0 + bar_w, 11 + y_off, COL_BG_LIGHT);
        if (fill_w > 0) {
            fb_fill_rect(bar_x0, 10 + y_off, bar_x0 + fill_w, 11 + y_off, COL_WALL_HI_ODD);
        }
    }

    /* ---- TOP-RIGHT STEPPED BOX (split cleanly with zero overdraw!) ---- */
    int sec_w = fb_text_big_width(sec_buf);
    const char *lbl = g_stages[s_stage].is_hyper ? "HYPER MODE" : "TIME";
    int lbl_w = fb_text_small_width(lbl, 1);

    int sec_x = 219 - sec_w;
    int deep_top = sec_x - 8;
    int deep_bot = deep_top + 9;
    int deep_mid = deep_top + 5;

    int lbl_right = deep_top - 2;
    int strip_top = lbl_right - lbl_w - 10;
    int strip_bot = strip_top + 6;

    fb_fill_htrap(y_off, 11 + y_off, strip_top, strip_bot, SCREEN_W - 1, SCREEN_W - 1, COL_BLACK);
    fb_fill_htrap(12 + y_off, 19 + y_off, deep_mid, deep_bot, SCREEN_W - 1, SCREEN_W - 1, COL_BLACK);

    if (2 + y_off >= -8)  obj_text_small_right(lbl_right, 2 + y_off, lbl, 0);
    if (1 + y_off >= -16) obj_text_big(sec_x, 1 + y_off, sec_buf, 1);
    if (9 + y_off >= -8)  obj_text_small(220, 9 + y_off, sub_buf, 1);
}

void game_render(void) {
    const StageInfo *st = &g_stages[s_stage];
    obj_text_begin();

    switch (s_state) {
        case STATE_TITLE: {
            /* Slow sweeping diagonal rays converging far below screen (cy=215) matching title_menu.mp4 */
            Cam3D tcam;
            build_cam3d(&tcam, CENTER_X, 215, 0, 0, BASE_INNER_R, 0, 0);
            render_bg_wedges_3d(&tcam, 6, (s_world_angle_q8 >> 8) & ANGLE_MASK, 21845, false);

            if (s_flashlight_timer > 0) break;

            obj_text_set_palbank(0, rgb15(255, 255, 255), rgb15(0, 0, 0));
            obj_text_set_palbank(1, rgb15(176, 176, 176), rgb15(0, 0, 0));
            obj_text_set_palbank(2, rgb15(112, 112, 112), rgb15(0, 0, 0));

            if (s_title_overlay == 1) {
                /* LEADERBOARDS floating over gray wedges */
                draw_corner_tab_right(92, 13, 7, COL_HUD_BG, COL_HUD_BORDER);
                obj_text_small_right(236, 3, "B - MENU", 0);

                obj_text_big_center(CENTER_X, 18, "LEADERBOARDS", 0);
                char sub[32];
                const char *sn = g_stages[s_scores_stage].name;
                int si = 0;
                while (sn[si] && si < 22) { sub[si] = sn[si]; si++; }
                sub[si] = '\0';
                fb_text_small_center(CENTER_X, 38, sub, COL_WHITE, 1);
                fb_text_small_center(CENTER_X, 48, "LOCAL TOP 5", COL_ACCENT, 1);

                for (int i = 0; i < LEADERBOARD_MAX; i++) {
                    char row_num[4], tb[16];
                    row_num[0] = (char)('1' + i);
                    row_num[1] = '\0';
                    const LeaderEntry *e = &g_save.board[s_scores_stage][i];
                    bool is_you = (e->name[0] == 'Y' && e->name[1] == 'O' && e->name[2] == 'U');
                    u8 rcol = is_you ? COL_WHITE : COL_ACCENT;
                    format_time(tb, e->frames);
                    int ry = 64 + i * 14;
                    fb_text_small(36, ry, row_num, rcol, 1);
                    fb_text_small(50, ry, e->name, rcol, 1);
                    int tw = fb_text_small_width(tb, 1);
                    fb_text_small(204 - tw, ry, tb, rcol, 1);
                }

                fb_text_small_center(CENTER_X, 144, "L/R - CHANGE STAGE", COL_WHITE, 1);
                break;
            }

            if (s_title_overlay == 2) {
                /* Exact PC Credits: 3 pages when locked, 4 pages (Page 4/4 = Rewatch Ending) when unlocked! */
                int total_pages = all_levels_unlocked() ? 4 : 3;
                draw_corner_tab_right(92, 13, 7, COL_HUD_BG, COL_HUD_BORDER);
                obj_text_small_right(236, 3, "B - MENU", 0);

                if (s_credits_page == 0) {
                    fb_text_small(10, 22, "GAME BY", COL_ACCENT, 1);
                    fb_text_small(70, 20, "TERRY CAVANAGH", COL_WHITE, 1);
                    fb_text_small(70, 29, "DISTRACTIONWARE.COM", COL_HUD_BORDER, 1);

                    fb_text_small(10, 42, "MUSIC BY", COL_ACCENT, 1);
                    fb_text_small(70, 40, "CHIPZEL", COL_WHITE, 1);
                    fb_text_small(70, 49, "CHIPZELMUSIC.BANDCAMP.COM", COL_HUD_BORDER, 1);

                    fb_text_small(10, 62, "VOICE BY", COL_ACCENT, 1);
                    fb_text_small(70, 60, "JENN FRANK", COL_WHITE, 1);
                    fb_text_small(70, 69, "INFINITELIVES.NET", COL_HUD_BORDER, 1);

                    fb_text_small(10, 82, "PORT BY", COL_ACCENT, 1);
                    fb_text_small(70, 80, "WHISP", COL_WHITE, 1);
                    fb_text_small(70, 89, "WHISP.MOE", COL_HUD_BORDER, 1);
                } else if (s_credits_page == 1) {
                    fb_text_small_center(CENTER_X, 20, "TESTING AND FEEDBACK BY", COL_ACCENT, 1);
                    for (int i = 0; i < 6; i++) {
                        int rw = fb_text_small_width(s_testers_p1[i], 1);
                        fb_text_small(114 - rw, 36 + i * 11, s_testers_p1[i], COL_WHITE, 1);
                        fb_text_small(126, 36 + i * 11, s_testers_p1[i + 6], COL_WHITE, 1);
                    }
                } else if (s_credits_page == 2) {
                    fb_text_small_center(CENTER_X, 20, "TESTING AND FEEDBACK BY", COL_ACCENT, 1);
                    for (int i = 0; i < 5; i++) {
                        int rw = fb_text_small_width(s_testers_p2[i], 1);
                        fb_text_small(114 - rw, 38 + i * 12, s_testers_p2[i], COL_WHITE, 1);
                        fb_text_small(126, 38 + i * 12, s_testers_p2[i + 5], COL_WHITE, 1);
                    }
                } else {
                    /* Page 4/4 (exact desktop layout from ending-credits-select-spec.md §2.3!) */
                    fb_text_small_center(CENTER_X, 52, "REWATCH THE ENDING?", COL_ACCENT, 1);
                    fb_text_small_center(CENTER_X, 72, "PRESS A TO CONFIRM", COL_WHITE, 1);
                }

                /* Shared Credits bottom chrome */
                draw_arrow_button_left(14, 108, s_btn_left_press > 0, COL_HUD_BG, COL_HUD_BORDER, COL_BLACK, COL_BLACK);
                draw_arrow_button_right(181, 108, s_btn_right_press > 0, COL_HUD_BG, COL_HUD_BORDER, COL_BLACK, COL_BLACK);
                obj_text_big_center(CENTER_X, 110, "CREDITS", 0);
                char pbuf[10] = { 'P','A','G','E',' ',(char)('1'+s_credits_page),'/',(char)('0'+total_pages),'\0' };
                fb_text_small_center(CENTER_X, 129, pbuf, COL_ACCENT, 1);
                fb_text_small_center(CENTER_X, 146, "THANK YOU FOR PLAYING", COL_WHITE, 1);
                break;
            }

            if (s_title_overlay == 3) {
                /* OPTIONS menu (and PAL 101 red WARNING screen when confirming DELETE RECORDS!) */
                draw_corner_tab_right(92, 13, 7, COL_HUD_BG, COL_HUD_BORDER);
                obj_text_small_right(236, 3, s_opt_delete_confirm ? "B - CANCEL" : "B - MENU", 0);

                if (s_opt_delete_confirm) {
                    obj_text_big_center(CENTER_X, 34, "WARNING", 0);
                    fb_text_small_center(CENTER_X, 66, "THIS WILL DELETE YOUR PROGRESS", COL_WHITE, 1);
                    fb_text_small_center(CENTER_X, 82, "ARE YOU SURE?", COL_ACCENT, 1);
                    fb_text_small_center(CENTER_X, 132, "PRESS A TO CONFIRM", COL_WHITE, 1);
                    break;
                }

                obj_text_big_center(CENTER_X, 24, "OPTIONS", 0);

                const char *num[11] = { "0","1","2","3","4","5","6","7","8","9","10" };
                char mv_buf[24] = "MUSIC VOLUME: ";
                char sv_buf[24] = "SOUND VOLUME: ";
                int p = 14;
                for (int k = 0; num[g_save.music_vol][k]; k++) mv_buf[p++] = num[g_save.music_vol][k];
                mv_buf[p++] = '/'; mv_buf[p++] = '1'; mv_buf[p++] = '0'; mv_buf[p] = '\0';
                p = 14;
                for (int k = 0; num[g_save.sfx_vol][k]; k++) sv_buf[p++] = num[g_save.sfx_vol][k];
                sv_buf[p++] = '/'; sv_buf[p++] = '1'; sv_buf[p++] = '0'; sv_buf[p] = '\0';

                const char *rows[OPT_COUNT];
                rows[OPT_CONTROLS] = g_save.reverse_ab ? "CONTROLS: A-L B-R" : "CONTROLS: B-L A-R";
                rows[OPT_MUSIC]    = mv_buf;
                rows[OPT_SFX]      = sv_buf;
                rows[OPT_DELETE]   = "DELETE RECORDS";

                for (int r = 0; r < OPT_COUNT; r++) {
                    int ry = 54 + r * 18;
                    if (r == s_opt_cursor) {
                        fb_fill_rect(42, ry - 4, 198, ry + 11, COL_HUD_BORDER);
                        fb_fill_rect(43, ry - 3, 197, ry + 10, COL_HUD_BG);
                    }
                    fb_text_small_center(CENTER_X, ry, rows[r], COL_WHITE, 1);
                }

                fb_text_small_center(CENTER_X, 142, "L/R/A - CHANGE", COL_ACCENT, 1);
                break;
            }

            /* Main Title Screen: STATIONARY SUPER / HEXAGON logo (1 ARM IWRAM call!) */
            fb_draw_rle_spans(36, 36, g_logo_super_spans, LOGO_SUPER_SPAN_COUNT, COL_WHITE);
            fb_draw_rle_spans(62, 61, g_logo_hexagon_spans, LOGO_HEXAGON_SPAN_COUNT, COL_WHITE);

            draw_arrow_button_left(14, 102, s_btn_left_press > 0, COL_HUD_BG, COL_HUD_BORDER, COL_BLACK, COL_BLACK);
            draw_trapezoid_banner(CENTER_X, 106, 108, 96, 16, COL_HUD_BG, COL_HUD_BORDER, 0xFF);
            draw_arrow_button_right(181, 102, s_btn_right_press > 0, COL_HUD_BG, COL_HUD_BORDER, COL_BLACK, COL_BLACK);

            obj_text_small_center(CENTER_X, 110, s_title_items[s_title_cursor], 1);
            obj_text_small_center(CENTER_X, 144, "PRESS A TO SELECT", 0);
            break;
        }

        case STATE_SELECT: {
            const int poly_cx = CENTER_X;
            const int poly_cy = 132;
            bool unlocked = stage_is_unlocked(s_stage);
            int enter_y = s_select_enter_slide;
            int sel_ang = (s_world_angle_q8 >> 8) & ANGLE_MASK;

            /* Exact Stage Select 3D tilt (tilt_y = 45 deg, roll = -player_lean deg!) */
            Cam3D scam;
            build_cam3d(&scam, poly_cx, poly_cy, s_tilt_y, -s_player_lean, s_center_r, 0, 0);

            /* Background wedges spin smoothly in lockstep with bottom hexagon during stage switch! */
            render_bg_wedges_3d(&scam, 6, sel_ang, 21845, false);

            if (s_flashlight_timer > 0) break;

            s32 outer_r_q4 = (s_center_r + s_beat_pulse) << 4;
            s32 inner_r_q4 = outer_r_q4 - (CENTER_BORDER << 4);
            Pt2D poly_in[6], poly_out[6];
            for (int i = 0; i < 6; i++) {
                int a = side_angle(i, 6, sel_ang);
                s32 ca = fx_cos(a), sa = fx_sin(a);
                poly_out[i] = cam3d_project(&scam, (outer_r_q4 * ca) >> FX_SHIFT, (outer_r_q4 * sa) >> FX_SHIFT);
                poly_in[i]  = cam3d_project(&scam, (inner_r_q4 * ca) >> FX_SHIFT, (inner_r_q4 * sa) >> FX_SHIFT);
            }
            u8 poly_col = unlocked ? COL_WALL : COL_HUD_BORDER;
            fb_draw_poly_ring(poly_in, poly_out, 6, COL_BG_DARK, poly_col, true);

            /* Double-layered player triangle pinned at 12 o'clock, banking by -4*player_lean! */
            s32 pr_q4 = outer_r_q4 + (PLAYER_ORBIT_GAP << 4);
            int top_a = 384; /* 270 deg = 12 o'clock */
            s32 pcx_q4 = (pr_q4 * fx_cos(top_a)) >> FX_SHIFT;
            s32 pcy_q4 = (pr_q4 * fx_sin(top_a)) >> FX_SHIFT;
            int bank = deg_to_512(-s_player_lean * 4);
            int a0 = (top_a + bank) & ANGLE_MASK;
            int a1 = (a0 + 171) & ANGLE_MASK;
            int a2 = (a0 + 341) & ANGLE_MASK;
            s32 tr_q4 = (PLAYER_TRI_R + 2) << 4;
            Pt2D v0 = cam3d_project(&scam, pcx_q4 + ((tr_q4 * fx_cos(a0)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a0)) >> FX_SHIFT));
            Pt2D v1 = cam3d_project(&scam, pcx_q4 + ((tr_q4 * fx_cos(a1)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a1)) >> FX_SHIFT));
            Pt2D v2 = cam3d_project(&scam, pcx_q4 + ((tr_q4 * fx_cos(a2)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a2)) >> FX_SHIFT));
            fb_fill_tri(v0.x, v0.y + 2, v1.x, v1.y + 2, v2.x, v2.y + 2, unlocked ? COL_DIM : COL_HUD_BG);
            fb_fill_tri(v0.x, v0.y, v1.x, v1.y, v2.x, v2.y, unlocked ? COL_PLAYER : COL_HUD_BORDER);

            obj_text_set_palbank(0, rgb15(255, 255, 255), rgb15(0, 0, 0));
            obj_text_set_palbank(1, rgb15(168, 168, 168), rgb15(0, 0, 0));
            obj_text_set_palbank(2, rgb15(0, 0, 0), rgb15(0, 0, 0));
            obj_text_set_palbank(3, PAL_BG_MEM[COL_WALL_HI], rgb15(0, 0, 0));

            if (!unlocked) {
                draw_corner_tab_left(96, 13, 7, COL_HUD_BG, COL_HUD_BORDER);
                draw_corner_tab_right(108, 13, 7, COL_HUD_BG, COL_HUD_BORDER);
                obj_text_small(3, 3, "L - HIGH SCORES", 0);
                obj_text_small_right(237, 3, "B - MENU", 0);

                fb_fill_rect(0, 24 - enter_y, SCREEN_W - 1, 68 - enter_y, COL_BLACK);
                /* Use hardware OAM sprites (200 cycles vs ~45k software fb_text!) -> ZERO locked switch lag! */
                obj_text_big_center(CENTER_X, 29 - enter_y, "LOCKED", 1);
                obj_text_small_center(CENTER_X, 52 - enter_y, s_unlock_hints[st->base_stage], 0);

                draw_arrow_button_left(10, 112, s_btn_left_press > 0, COL_HUD_BG, COL_HUD_BORDER, COL_BLACK, COL_BLACK);
                draw_arrow_button_right(185, 112, s_btn_right_press > 0, COL_HUD_BG, COL_HUD_BORDER, COL_BLACK, COL_BLACK);
                break;
            }

            int tab_bank = pal_uses_dark_btn_text() ? 2 : 0;

            draw_corner_tab_left(96, 13, 7, COL_PLAYER_ALT, COL_WALL);
            draw_corner_tab_right(108, 13, 7, COL_PLAYER_ALT, COL_WALL);
            obj_text_small(3, 3, "L - HIGH SCORES", tab_bank);
            obj_text_small_right(237, 3, "B - MENU", tab_bank);

            fb_fill_rect(0, 22 - enter_y, SCREEN_W - 1, 64 - enter_y, COL_BLACK);
            if (PAL_BG_MEM[COL_BG_DARK] == 0) {
                fb_hline(0, SCREEN_W - 1, 22 - enter_y, COL_WALL);
                fb_hline(0, SCREEN_W - 1, 64 - enter_y, COL_WALL);
            }
            if (st->is_hyper) {
                fb_fill_quad(154, 12 - enter_y, SCREEN_W, 12 - enter_y,
                             SCREEN_W, 22 - enter_y, 162, 22 - enter_y, COL_BLACK);
                obj_text_small_right(236, 14 - enter_y, "HYPER MODE", 0);
            }

            obj_text_big(40, 25 - enter_y, s_base_names[st->base_stage], 3);
            obj_text_small(44, 44 - enter_y, "DIFFICULTY:", 1);
            obj_text_small(118, 44 - enter_y, st->difficulty, 0);

            char best_buf[16];
            format_time(best_buf, g_save.best_frames[s_stage]);
            obj_text_small(44, 53 - enter_y, "BEST TIME:", 1);
            obj_text_small(118, 53 - enter_y, best_buf, 0);

            draw_trapezoid_banner(CENTER_X, 68 - (enter_y >> 1), 130, 118, 15, COL_PLAYER_ALT, COL_WALL, 0xFF);
            obj_text_small_center(CENTER_X, 72 - (enter_y >> 1), "PRESS A TO START", tab_bank);

            draw_arrow_button_left(10, 112, s_btn_left_press > 0, COL_WALL, COL_WALL_HI, COL_BLACK, COL_BLACK);
            draw_arrow_button_right(185, 112, s_btn_right_press > 0, COL_WALL, COL_WALL_HI, COL_BLACK, COL_BLACK);
            break;
        }

        case STATE_PLAYING:
        case STATE_DYING: {
            if (s_flashlight_timer > 0) {
                /* All BG palette slots are pure white during 5-frame flashlight():
                 * instant DMA clear saves ~180k cycles right on death/sram_save frames! */
                fb_clear(COL_WHITE);
                break;
            }

            int xrot_deg = s_sway_angle + ((s_active_base_stage == 1) ? s_otis_angle : 0);
            Cam3D gcam;
            build_cam3d(&gcam, CENTER_X, CENTER_Y, s_tilt_y, xrot_deg, s_center_r, s_zoom_z_offset, 0);

            /* Exact background lane color swap every 45 frames (0.75s) when lane_swap == 1! */
            bool swap_alt = s_lane_swap && (((s_survive_frames / 45u) & 1u) != 0);
            render_scene_3d_ex(&gcam, s_sides, s_center_r, s_beat_pulse, true, true, false, swap_alt);

            if (!s_player_alive) {
                /* Exact flat 2D hollow expanding TRIANGULAR shockwave ring (15f loop) */
                int pa = ((s_world_angle_q8 >> 8) + (s_player_angle_q8 >> 8)) & ANGLE_MASK;
                s32 pr_q4 = (s_center_r + s_beat_pulse + PLAYER_ORBIT_GAP) << 4;
                Pt2D pc = cam3d_project(&gcam, (pr_q4 * fx_cos(pa)) >> FX_SHIFT, (pr_q4 * fx_sin(pa)) >> FX_SHIFT);
                int phase = s_death_timer % 15;
                int r_out_q4 = (phase + 8) << 4;
                int r_in_q4  = (phase + 6) << 4;
                Pt2D po[3], pi[3];
                for (int k = 0; k < 3; k++) {
                    int ka = (pa + (k * ANGLE_MAX) / 3) & ANGLE_MASK;
                    s32 ca = fx_cos(ka), sa = fx_sin(ka);
                    po[k].x = (s16)(pc.x + ((r_out_q4 * ca + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
                    po[k].y = (s16)(pc.y + ((r_out_q4 * sa + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
                    pi[k].x = (s16)(pc.x + ((r_in_q4  * ca + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
                    pi[k].y = (s16)(pc.y + ((r_in_q4  * sa + (1 << (FX_SHIFT + 3))) >> (FX_SHIFT + 4)));
                }
                for (int k = 0; k < 3; k++) {
                    int n = (k + 1) % 3;
                    fb_line(po[k].x, po[k].y, po[n].x, po[n].y, COL_WALL_HI_ODD);
                    fb_line(pi[k].x, pi[k].y, pi[n].x, pi[n].y, COL_WALL_HI_ODD);
                }

                /* Keep in-game HUD visible during 1s death pause (t<60), then smoothly slide it
                 * away upward as the camera zooms out (t=60..72)! */
                int hud_y_off = (s_death_timer >= 60) ? -((s_death_timer - 60) * 2) : 0;
                draw_hud_corner_boxes(s_survive_frames, g_save.best_frames[s_stage], hud_y_off);
                break;
            }

            draw_hud_corner_boxes(s_survive_frames, g_save.best_frames[s_stage], 0);
            break;
        }

        case STATE_GAMEOVER: {
            Cam3D gocam;
            build_cam3d(&gocam, CENTER_X, CENTER_Y, s_tilt_y, 0, s_center_r, 0, 0);
            bool swap_alt = s_lane_swap && (((s_survive_frames / 45u) & 1u) != 0);
            render_scene_3d_ex(&gocam, s_sides, s_center_r, s_beat_pulse, false, false, false, swap_alt);

            /* Hollow player triangle orbiting the zoomed-in center hexagon */
            int pa = ((s_world_angle_q8 >> 8) + (s_player_angle_q8 >> 8)) & ANGLE_MASK;
            s32 pr_q4 = (s_center_r + s_beat_pulse + PLAYER_ORBIT_GAP) << 4;
            s32 pcx_q4 = (pr_q4 * fx_cos(pa)) >> FX_SHIFT;
            s32 pcy_q4 = (pr_q4 * fx_sin(pa)) >> FX_SHIFT;
            s32 tr_q4 = (PLAYER_TRI_R + 4) << 4;
            int a1 = (pa + 171) & ANGLE_MASK;
            int a2 = (pa + 341) & ANGLE_MASK;
            Pt2D tip = cam3d_project(&gocam, pcx_q4 + ((tr_q4 * fx_cos(pa)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(pa)) >> FX_SHIFT));
            Pt2D bl  = cam3d_project(&gocam, pcx_q4 + ((tr_q4 * fx_cos(a1)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a1)) >> FX_SHIFT));
            Pt2D br  = cam3d_project(&gocam, pcx_q4 + ((tr_q4 * fx_cos(a2)) >> FX_SHIFT), pcy_q4 + ((tr_q4 * fx_sin(a2)) >> FX_SHIFT));
            fb_line(tip.x, tip.y, bl.x, bl.y, COL_WALL_HI);
            fb_line(bl.x, bl.y, br.x, br.y, COL_WALL_HI);
            fb_line(br.x, br.y, tip.x, tip.y, COL_WALL_HI);

            /* Exact binary celebration screen (drawgui_shapes @ 0x44b5cd, drawgui_text @ 0x44f0a6):
             * When win_flag > 0, ONLY show the CONGRATULATIONS celebration screen —
             * NEVER the normal Game Over panels! */
            if (s_win_flag > 0) {
                bool has_border = (st->base_stage == 1 && PAL_BG_MEM[COL_BG_DARK] == 0);
                if (has_border) {
                    fb_fill_rect(0, 44, SCREEN_W - 1, 101, COL_WALL);
                }
                fb_fill_rect(0, 45, SCREEN_W - 1, 100, COL_BLACK);

                u16 blink_fg = ((s_frame_counter >> 2) & 1) ? rgb15(255, 255, 255) : rgb15(200, 200, 200);
                obj_text_set_palbank(0, rgb15(255, 255, 255), rgb15(0, 0, 0));
                obj_text_set_palbank(1, blink_fg, rgb15(0, 0, 0));

                if (s_win_flag == 1) {
                    obj_text_big_center(CENTER_X, 53, "CONGRATULATIONS", 1);
                    obj_text_small_center(CENTER_X, 74, "LEVEL COMPLETE", 0);
                    if (!st->is_hyper) {
                        obj_text_small_center(CENTER_X, 86, "A NEW HYPER MODE IS AVAILABLE", 0);
                    } else {
                        int sides_done = 0;
                        for (int i = 0; i < STAGE_COUNT; i++) {
                            if (g_save.best_frames[i] >= 3600u) sides_done++;
                        }
                        char sbuf[24] = "0/6 SIDES COMPLETE";
                        sbuf[0] = (char)('0' + sides_done);
                        obj_text_small_center(CENTER_X, 86, sbuf, 0);
                    }
                } else {
                    obj_text_big_center(CENTER_X, 54, "CONGRATULATIONS", 1);
                    obj_text_big_center(CENTER_X, 76, "GAME COMPLETE", 0);
                }

                if (s_win_lockout_timer >= 60) {
                    if (has_border) {
                        fb_fill_htrap(142, SCREEN_H - 1, 51, 42, 189, 198, COL_WALL);
                    }
                    fb_fill_htrap(143, SCREEN_H - 1, 52, 44, 188, 196, COL_BLACK);
                    obj_text_small_center(CENTER_X, 148, "PRESS A TO CONTINUE", 0);
                }
                break;
            }

            /* Exact horizontal/vertical slide-in over 10 frames (ui_slide: 10 -> 0) */
            int sl = s_gameover_slide;
            int sx = sl * 12; /* left panels slide -sx, right panels slide +sx */
            int sy = sl * 2;  /* top tabs slide -sy, bottom bar slides +sy */
            bool has_border = (st->base_stage == 1 && PAL_BG_MEM[COL_BG_DARK] == 0);

            /* Top corner tabs: L - HIGH SCORES / B - SELECT (exact PC COL_WALL border + steady black text on PAL 9/30/7!) */
            int go_tab_bank = pal_uses_dark_btn_text() ? 2 : 0;

            if (sy == 0) {
                draw_corner_tab_left(96, 13, 7, COL_PLAYER_ALT, COL_WALL);
                draw_corner_tab_right(112, 13, 7, COL_PLAYER_ALT, COL_WALL);
            } else {
                fb_fill_htrap(-sy, 13 - sy, 0, 0, 96, 89, COL_PLAYER_ALT);
                fb_fill_htrap(-sy, 13 - sy, 128, 135, SCREEN_W - 1, SCREEN_W - 1, COL_PLAYER_ALT);
            }

            /* Left slanted solid BLACK banner (top-right 122, bottom-right 144, y=50..102) */
            if (has_border) {
                fb_fill_htrap(49, 103, -sx, -sx, 123 - sx, 146 - sx, COL_WALL);
            }
            fb_fill_htrap(50, 102, -sx, -sx, 122 - sx, 144 - sx, COL_BLACK);

            /* Right STEPPED LAST box (split cleanly y=50..63 + y=64..70, zero overdraw!) */
            char lsec[8], lsub[8];
            format_time_split(lsec, lsub, s_survive_frames);
            int lsec_w = fb_text_big_width(lsec);
            int ldeep_top = 216 - lsec_w - 7 + sx;
            int ldeep_bot = ldeep_top + 9;
            int ldeep_mid = ldeep_top + 6;
            if (has_border) {
                fb_fill_htrap(49, 64, 135 + sx, 141 + sx, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_WALL);
                fb_fill_htrap(64, 71, ldeep_mid - 1, ldeep_bot - 1, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_WALL);
            }
            fb_fill_htrap(50, 63, 136 + sx, 142 + sx, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_BLACK);
            fb_fill_htrap(64, 70, ldeep_mid, ldeep_bot, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_BLACK);

            /* Right lower BEST / NEW RECORD box (zero overdraw!) */
            char bsec[8], bsub[8];
            format_time_split(bsec, bsub, g_save.best_frames[s_stage]);
            int bsec_w = fb_text_big_width(bsec);
            if (s_new_best) {
                if (has_border) {
                    fb_fill_htrap(79, 94, 147 + sx, 153 + sx, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_WALL);
                }
                fb_fill_htrap(80, 93, 148 + sx, 154 + sx, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_BLACK);
            } else {
                int bdeep_top = 216 - bsec_w - 7 + sx;
                int bdeep_bot = bdeep_top + 9;
                int bdeep_mid = bdeep_top + 6;
                if (has_border) {
                    fb_fill_htrap(79, 94, 147 + sx, 153 + sx, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_WALL);
                    fb_fill_htrap(94, 101, bdeep_mid - 1, bdeep_bot - 1, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_WALL);
                }
                fb_fill_htrap(80, 93, 148 + sx, 154 + sx, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_BLACK);
                fb_fill_htrap(94, 100, bdeep_mid, bdeep_bot, SCREEN_W - 1 + sx, SCREEN_W - 1 + sx, COL_BLACK);
            }

            /* Bottom center black trapezoid (flat bottom, slanted inward / \) */
            if (has_border) {
                fb_fill_htrap(142 + sy, SCREEN_H - 1 + sy, 63, 54, 177, 186, COL_WALL);
            }
            fb_fill_htrap(143 + sy, SCREEN_H - 1 + sy, 64, 56, 176, 184, COL_BLACK);

            obj_text_set_palbank(0, rgb15(255, 255, 255), rgb15(0, 0, 0));
            obj_text_set_palbank(1, rgb15(215, 215, 215), rgb15(0, 0, 0));
            obj_text_set_palbank(2, rgb15(0, 0, 0), rgb15(0, 0, 0));

            obj_text_small(3, 3 - sy, "L - HIGH SCORES", go_tab_bank);
            obj_text_small_right(237, 3 - sy, "B - SELECT", go_tab_bank);

            /* Left panel text + crisp well-spaced rotating drawlevel() icon (Steam 2eb71d17!) */
            char lvl_buf[12] = { 'L','E','V','E','L',' ',(char)('1' + s_last_rank),'\0' };
            obj_text_big(4 - sx, 54, lvl_buf, 0);
            /* Rank icon placed cleanly in the open black space well to the right of LEVEL X */
            draw_rank_icon(113 - sx, 67, s_last_rank, (s_world_angle_q8 >> 8) & ANGLE_MASK, COL_WALL_HI);

            int lvl_w = fb_text_big_width(lvl_buf);
            int rn_w  = fb_text_small_width(s_rank_names[s_last_rank], 1);
            obj_text_small(4 + lvl_w - rn_w - sx, 71, s_rank_names[s_last_rank], 0);

            if (s_last_rank < 5) {
                u32 next_s = s_rank_frames[s_last_rank + 1] / 60u;
                char nbuf[16] = "00 SECONDS";
                nbuf[0] = (char)('0' + (next_s / 10u));
                nbuf[1] = (char)('0' + (next_s % 10u));
                obj_text_small(34 - sx, 82, "NEXT LEVEL AT", 0);
                obj_text_small(52 - sx, 92, nbuf, 0);
            } else {
                /* Exact binary string (0x559815): Game Over at LEVEL 6 always says STAGE COMPLETE! */
                obj_text_small(28 - sx, 87, "STAGE COMPLETE", 0);
            }

            /* Right LAST stepped text: white LAST + BIG gray seconds + small :ff */
            obj_text_small(143 + sx, 53, "LAST", 0);
            obj_text_big(216 - lsec_w + sx, 52, lsec, 1);
            obj_text_small(217 + sx, 60, lsub, 1);

            /* Right BEST / NEW RECORD text */
            if (s_new_best) {
                obj_text_small(158 + sx, 83, "NEW RECORD", 0);
            } else {
                obj_text_small(155 + sx, 83, "BEST", 0);
                obj_text_big(216 - bsec_w + sx, 82, bsec, 1);
                obj_text_small(217 + sx, 90, bsub, 1);
            }

            obj_text_small_center(CENTER_X, 148 + sy, "PRESS A TO RETRY", 0);
            break;
        }

        case STATE_WIN:
            break;

        case STATE_ENDING: {
            /* Exact Secret Ending rendering (compose3dframe_ending + draw3dscene_ending + finale!) */
            if (s_ending_finale_state > 0) {
                fb_clear(COL_BLACK);
                if (s_flashlight_timer > 0) break;

                Cam3D fcam;
                build_cam3d(&fcam, CENTER_X, CENTER_Y, 0, 0, s_center_r, 0, 0);
                int world_ang = (s_world_angle_q8 >> 8) & ANGLE_MASK;
                Pt2D poly_in[6], poly_out[6];
                s32 out_r_q4 = s_center_r << 4;
                s32 hole_r_q4 = (s_center_r - 14) << 4;
                for (int i = 0; i < 6; i++) {
                    int a = side_angle(i, 6, world_ang);
                    s32 ca = fx_cos(a), sa = fx_sin(a);
                    poly_out[i] = cam3d_project(&fcam, (out_r_q4  * ca) >> FX_SHIFT, (out_r_q4  * sa) >> FX_SHIFT);
                    poly_in[i]  = cam3d_project(&fcam, (hole_r_q4 * ca) >> FX_SHIFT, (hole_r_q4 * sa) >> FX_SHIFT);
                }
                fb_draw_poly_ring(poly_in, poly_out, 6, COL_BLACK, COL_WHITE, false);

                if (s_ending_finale_state >= 2) {
                    u16 blink_fg = ((s_frame_counter >> 2) & 1) ? rgb15(255, 255, 255) : rgb15(200, 200, 200);
                    obj_text_set_palbank(0, rgb15(255, 255, 255), rgb15(0, 0, 0));
                    obj_text_set_palbank(1, blink_fg, rgb15(0, 0, 0));
                    fb_fill_rect(0, 45, SCREEN_W - 1, 100, COL_BLACK);
                    obj_text_big_center(CENTER_X, 54, "CONGRATULATIONS", 1);
                    obj_text_big_center(CENTER_X, 76, "GAME COMPLETE", 0);
                    if (s_win_lockout_timer >= 60) {
                        fb_fill_htrap(143, SCREEN_H - 1, 52, 44, 188, 196, COL_BLACK);
                        obj_text_small_center(CENTER_X, 148, "PRESS A TO CONTINUE", 0);
                    }
                }
                break;
            }

            if (s_flashlight_timer > 0) {
                fb_clear(COL_WHITE);
                break;
            }

            Cam3D ecam;
            int exrot = s_sway_angle + s_otis_angle - s_player_lean;
            build_cam3d(&ecam, CENTER_X, CENTER_Y, s_tilt_y, exrot, s_center_r, s_zoom_z_offset, 0);
            /* Exact 750 ms alternating background wedge flip from compose3dframe_ending @ 0x46354f! */
            bool swap_alt = (((s_ending_ms / 750u) & 1u) != 0);
            render_scene_3d_ex(&ecam, s_sides, s_center_r, s_beat_pulse, true, false, true, swap_alt);
            break;
        }
    }
}
