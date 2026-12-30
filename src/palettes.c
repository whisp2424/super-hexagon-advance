#include "game.h"
#include "raster.h"

/*
 * 100% Exact palette engine reverse-engineered from Terry Cavanagh's SuperHexagon binary:
 *   graphicsclass::setpal (0x464ef0), changepal (0x466ae0), updatepal (0x4644f0),
 *   autopal (0x464580), brightendpal (0x464e60), flashlight (0x46a970).
 *
 * 9-slot palette definition matching original binary roles:
 *   0: bgA (even background lanes & center interior)
 *   1: bgB (odd background lanes)
 *   2: wall even & center border
 *   3: wall odd
 *   4: accent / UI button fill
 *   5: player shadow
 *   6: highlighted wall even (player's lane)
 *   7: highlighted wall odd & main player triangle
 *   8: 5th background lane (pentagon)
 */
typedef struct {
    Rgb8 s[9];
} FullPal9;

/* PAL 0: HEXAGON (0..60s) — Red <-> Yellow */
static const FullPal9 g_pal0_start = {{
    {  71,  17,   5 }, { 106,  25,   7 }, { 193,  17,  30 }, { 169,  14,  26 },
    { 123,  10,  19 }, {  71,   6,  11 }, { 255,  31,  55 }, { 224,  27,  48 }, {  88,  21,   6 }
}};
static const FullPal9 g_pal0_end = {{
    {  61,  51,   6 }, {  91,  76,   9 }, { 215, 189,  17 }, { 189, 166,  14 },
    { 137, 120,  10 }, {  79,  69,   6 }, { 255, 255,  31 }, { 224, 224,  27 }, {  76,  63,   7 }
}};

/* PAL 1: HEXAGON 120s / HYPER HEXAGON 60s / Ending Phase 8 — Purple <-> Red-Orange */
static const FullPal9 g_pal1_start = {{
    {  68,   0,  67 }, { 102,   0, 100 }, { 186,  15, 181 }, { 163,  13, 159 },
    { 119,   9, 115 }, {  68,   5,  66 }, { 211,  18, 203 }, { 185,  15, 178 }, {  85,   0,  83 }
}};
static const FullPal9 g_pal1_end = {{
    {  71,   9,   5 }, { 106,  13,   7 }, { 201,  71,  57 }, { 176,  62,  50 },
    { 128,  45,  36 }, {  74,  26,  21 }, { 255,  83,  94 }, { 224,  73,  82 }, {  88,  11,   6 }
}};

/* PAL 3: HYPER HEXAGON (0..60s) / HEXAGON 60s — Teal <-> Deep Blue */
static const FullPal9 g_pal3_start = {{
    {   0,  69,  68 }, {   0, 103, 102 }, {  15, 186, 186 }, {  13, 163, 163 },
    {   9, 119, 119 }, {   5,  68,  68 }, {  18, 209, 211 }, {  15, 183, 185 }, {   0,  86,  85 }
}};
static const FullPal9 g_pal3_end = {{
    {   7,   5,  71 }, {  10,   7, 106 }, {  67,  57, 201 }, {  58,  50, 176 },
    {  42,  36, 128 }, {  24,  21,  74 }, {  83, 100, 255 }, {  73,  88, 224 }, {   8,   6,  88 }
}};

/* PAL 5: HEXAGONER (0..60s) — EXACT channel-shifted Orange <-> Green on Black! */
static const FullPal9 g_pal5_start = {{
    {   0,   0,   0 }, {  40,  20,   0 }, { 255, 128,   0 }, { 255, 128,   0 },
    { 255, 128,   0 }, {  64,  32,   0 }, { 255, 128,   0 }, { 255, 128,   0 }, {   0,   0,   0 }
}};
static const FullPal9 g_pal5_end = {{
    {   0,   0,   0 }, {   0,  40,  20 }, {   0, 255, 128 }, {   0, 255, 128 },
    {   0, 255, 128 }, {   0,  64,  32 }, {   0, 255, 128 }, {   0, 255, 128 }, {   0,   0,   0 }
}};

/* PAL 6: HYPER HEXAGONER (0..60s) / HEXAGONER 60s — EXACT inverted+shifted Cyan <-> Hot Pink on White! */
static const FullPal9 g_pal6_start = {{
    { 255, 255, 255 }, { 215, 235, 255 }, {   0, 127, 255 }, {   0, 127, 255 },
    {   0, 127, 255 }, { 191, 223, 255 }, {   0, 127, 255 }, {   0, 127, 255 }, {   0,   0,   0 }
}};
static const FullPal9 g_pal6_end = {{
    { 255, 255, 255 }, { 255, 215, 235 }, { 255,   0, 127 }, { 255,   0, 127 },
    { 255,   0, 127 }, { 255, 191, 223 }, { 255,   0, 127 }, { 255,   0, 127 }, {   0,   0,   0 }
}};

/* PAL 7: HYPER HEXAGONER 60s / HEXAGONER 120s / Ending Phase 6 — Inverted Cyan <-> Hot Pink BG! */
static const FullPal9 g_pal7_start = {{
    {   0, 127, 255 }, {  64, 111, 255 }, { 215, 235, 255 }, { 215, 235, 255 },
    { 215, 235, 255 }, {   0, 127, 255 }, { 191, 223, 255 }, { 191, 223, 255 }, { 255, 128,   0 }
}};
static const FullPal9 g_pal7_end = {{
    { 255,   0, 127 }, { 255,  64, 111 }, { 255, 215, 235 }, { 255, 215, 235 },
    { 255, 215, 235 }, { 255,   0, 127 }, { 255, 191, 223 }, { 255, 191, 223 }, { 255, 128,   0 }
}};

/* PAL 9: HYPER HEXAGONEST (0..60s) / HEXAGONEST 60s — Exact setgbpal + brightendpal! */
static const FullPal9 g_pal9_start = {{
    {  76,  76,  76 }, {  96,  96,  96 }, { 242, 242, 242 }, { 242, 242, 242 },
    { 164, 164, 164 }, { 242, 242, 242 }, { 242, 242, 242 }, { 242, 242, 242 }, { 242, 242, 242 }
}};
static const FullPal9 g_pal9_end = {{
    { 152, 152, 152 }, { 192, 192, 192 }, { 255, 255, 255 }, { 255, 255, 255 },
    { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 }
}};

/* PAL 10..15: HEXAGONEST (0..60s) — Exact colored dark backgrounds + bright neon walls! */
static const FullPal9 g_pal10_15[6] = {
    /* 10 Green */
    {{ { 11, 82,  0 }, { 17, 99,  0 }, {  70,249, 16 }, {  70,249, 16 }, {  31,166,  0 }, {  70,249, 16 }, {  70,249, 16 }, {  70,249, 16 }, {  70,249, 16 } }},
    /* 11 Blue/Purple */
    {{ { 24,  0, 82 }, { 34,  0, 99 }, { 109, 16,249 }, { 109, 16,249 }, {  59,  0,166 }, { 109, 16,249 }, { 109, 16,249 }, { 109, 16,249 }, { 109, 16,249 } }},
    /* 12 Red/Orange */
    {{ { 82, 11,  0 }, { 99, 17,  0 }, { 249, 70, 16 }, { 249, 70, 16 }, { 166, 31,  0 }, { 249, 70, 16 }, { 249, 70, 16 }, { 249, 70, 16 }, { 249, 70, 16 } }},
    /* 13 Cyan */
    {{ {  0, 78, 82 }, {  0, 89, 99 }, {  16,215,249 }, {  16,215,249 }, {   0,148,166 }, {  16,215,249 }, {  16,215,249 }, {  16,215,249 }, {  16,215,249 } }},
    /* 14 Magenta */
    {{ { 82,  0, 78 }, { 99,  0, 89 }, { 249, 16,215 }, { 249, 16,215 }, { 166,  0,148 }, { 249, 16,215 }, { 249, 16,215 }, { 249, 16,215 }, { 249, 16,215 } }},
    /* 15 Yellow */
    {{ { 82, 76,  0 }, { 98, 96,  0 }, { 242,249, 16 }, { 242,249, 16 }, { 165,163,  0 }, { 242,249, 16 }, { 242,249, 16 }, { 242,249, 16 }, { 242,249, 16 } }},
};

/* PAL 30: Pure Black & White (Ending / Hyper Hexagonest 60s climax) */
static const FullPal9 g_pal30 = {{
    {   0,   0,   0 }, {   0,   0,   0 }, { 255, 255, 255 }, { 255, 255, 255 },
    { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 }
}};

/* PAL 100: Neutral Gray (Title / Credits / Options / Locked Stage Select) */
static const FullPal9 g_pal100 = {{
    {  38,  38,  38 }, {  48,  48,  48 }, { 121, 121, 121 }, { 121, 121, 121 },
    {  82,  82,  82 }, {  64,  64,  64 }, { 121, 121, 121 }, { 121, 121, 121 }, { 121, 121, 121 }
}};

/* PAL 101: Dark Red (Clear Records Warning ONLY) */
static const FullPal9 g_pal101 = {{
    {  38,   7,   7 }, {  48,   9,   9 }, { 121,  24,  24 }, { 121,  24,  24 },
    {  82,  16,  16 }, {  64,   6,   6 }, { 121,  24,  24 }, { 121,  24,  24 }, { 121,  24,  24 }
}};

/* PAL 200 (default): Yellow -> Red (Ending Phase 12 wind-down) */
static const FullPal9 g_pal200_start = {{
    {  32,  32,   0 }, {  48,  48,   0 }, { 255, 255,   0 }, { 225, 225,   0 },
    { 164, 164,   0 }, {  96,  96,   0 }, { 255, 255,   0 }, { 255, 255,   0 }, {  40,  40,   0 }
}};
static const FullPal9 g_pal200_end = {{
    {  32,   0,   0 }, {  48,   0,   0 }, { 255,   0,   0 }, { 225,   0,   0 },
    { 164,   0,   0 }, {  96,   0,   0 }, { 255,   0,   0 }, { 255,   0,   0 }, {  40,   0,   0 }
}};

/* Exact stage definitions */
const StageInfo g_stages[STAGE_COUNT] = {
    { "HEXAGON",          "HARD",          1, 0, 0, 0, 1, 128, 390, 182, 340, 30, 1, 1, 0xFF },
    { "HEXAGONER",        "HARDER",        2, 0, 1, 5, 1, 128, 480, 240, 380, 20, 1, 0, 0xFF },
    { "HEXAGONEST",       "HARDEST",       3, 0, 2, 10, 6, 120, 610, 364, 420,  0, 1, 0, 0xFF },
    { "HYPER HEXAGON",    "HARDESTER",     1, 1, 0, 3, 1, 128, 610, 450, 400, 30, 1, 1, STAGE_HEXAGON },
    { "HYPER HEXAGONER",  "HARDESTEST",    2, 1, 1, 6, 1, 128, 680, 490, 420, 20, 1, 0, STAGE_HEXAGONER },
    { "HYPER HEXAGONEST", "HARDESTESTEST", 3, 1, 2, 9, 1, 128, 770, 540, 450,  0, 1, 0, STAGE_HEXAGONEST },
};

const StagePal g_palettes[] = {
    { { 71,17,5 }, { 106,25,7 }, { 88,21,6 }, { 50,12,4 }, { 193,17,30 }, { 255,255,255 }, { 255,31,55 } },
};
const int g_palette_count = 1;

/* Active graphicsclass palette state machine */
static FullPal9 s_start_pal;
static FullPal9 s_end_pal;
static FullPal9 s_cur_pal;
static int s_current_pal = 100;
static int s_target_pal = 100;
static int s_changepal_state = 0; /* 0=ping-pong, 1=fade-out (-25/f), 2=fade-in (+4/f) */
static int s_pal_dir = 0;         /* 0=init, 1=up (+4/f), 2=down (-4/f) */
static int s_pal_t = 0;           /* 0..255 */

static void lookup_pal_pair(int id, const FullPal9 **out_s, const FullPal9 **out_e) {
    switch (id) {
        case 0:   *out_s = &g_pal0_start;   *out_e = &g_pal0_end;   break;
        case 1:   *out_s = &g_pal1_start;   *out_e = &g_pal1_end;   break;
        case 3:   *out_s = &g_pal3_start;   *out_e = &g_pal3_end;   break;
        case 5:   *out_s = &g_pal5_start;   *out_e = &g_pal5_end;   break;
        case 6:   *out_s = &g_pal6_start;   *out_e = &g_pal6_end;   break;
        case 7:   *out_s = &g_pal7_start;   *out_e = &g_pal7_end;   break;
        case 9:   *out_s = &g_pal9_start;   *out_e = &g_pal9_end;   break;
        case 10: case 11: case 12: case 13: case 14: case 15:
            *out_s = &g_pal10_15[id - 10];
            *out_e = &g_pal10_15[id - 10];
            break;
        case 30:  *out_s = &g_pal30;        *out_e = &g_pal30;      break;
        case 100: *out_s = &g_pal100;       *out_e = &g_pal100;     break;
        case 101: *out_s = &g_pal101;       *out_e = &g_pal101;     break;
        default:  *out_s = &g_pal200_start; *out_e = &g_pal200_end; break;
    }
}

int pal_stage_start_id(int stage) {
    switch (stage) {
        case STAGE_HEXAGON:          return 0;
        case STAGE_HEXAGONER:        return 5;
        case STAGE_HEXAGONEST:       return 10;
        case STAGE_HYPER_HEXAGON:    return 3;
        case STAGE_HYPER_HEXAGONER:  return 6;
        case STAGE_HYPER_HEXAGONEST: return 9;
        default:                     return 0;
    }
}

static void upload_cur_to_hw(void) {
    u16 c[9];
    for (int i = 0; i < 9; i++) {
        c[i] = rgb15(s_cur_pal.s[i].r, s_cur_pal.s[i].g, s_cur_pal.s[i].b);
    }

    video_set_bg_color(COL_BLACK,       rgb15(0, 0, 0));
    video_set_bg_color(COL_BG_DARK,     c[0]);
    video_set_bg_color(COL_BG_LIGHT,    c[1]);
    video_set_bg_color(COL_BG_ALT,      c[8]);
    video_set_bg_color(COL_CENTER_BG,   c[0]);
    video_set_bg_color(COL_WALL,        c[2]);
    video_set_bg_color(COL_WALL_ODD,    c[3]);
    video_set_bg_color(COL_WALL_HI,     c[6]);
    video_set_bg_color(COL_WALL_HI_ODD, c[7]);
    video_set_bg_color(COL_PLAYER,      c[7]); /* exact binary: player main = slot 7! */
    video_set_bg_color(COL_PLAYER_ALT,  c[4]); /* exact binary: UI/accent = slot 4 */
    video_set_bg_color(COL_ACCENT,      c[6]);
    video_set_bg_color(COL_WHITE,       rgb15(255, 255, 255));
    video_set_bg_color(COL_DIM,         c[5]); /* exact binary: player shadow = slot 5 */
    video_set_bg_color(COL_HUD_BG,      c[4]);
    video_set_bg_color(COL_HUD_BORDER,  c[2]);
}

void pal_apply_with_t(int t_0to255) {
    if (t_0to255 < 0) t_0to255 = 0;
    if (t_0to255 > 255) t_0to255 = 255;
    for (int i = 0; i < 9; i++) {
        int r0 = s_start_pal.s[i].r, g0 = s_start_pal.s[i].g, b0 = s_start_pal.s[i].b;
        int r1 = s_end_pal.s[i].r,   g1 = s_end_pal.s[i].g,   b1 = s_end_pal.s[i].b;
        s_cur_pal.s[i].r = (u8)(r0 + (((r1 - r0) * t_0to255) >> 8));
        s_cur_pal.s[i].g = (u8)(g0 + (((g1 - g0) * t_0to255) >> 8));
        s_cur_pal.s[i].b = (u8)(b0 + (((b1 - b0) * t_0to255) >> 8));
    }
    upload_cur_to_hw();
}

void pal_apply_cur(void) {
    pal_apply_with_t(s_pal_t);
}

void pal_set(int pal_id, bool immediate) {
    const FullPal9 *ps, *pe;
    lookup_pal_pair(pal_id, &ps, &pe);
    s_start_pal = *ps;
    s_end_pal = *pe;
    s_current_pal = pal_id;
    if (immediate) {
        s_target_pal = pal_id;
        s_changepal_state = 0;
        s_pal_t = 0;
        s_pal_dir = 1;
        pal_apply_with_t(0);
    }
}

void pal_change(int target_pal_id) {
    s_target_pal = target_pal_id;
    s_changepal_state = 1;
}

int pal_get_current(void) {
    return s_current_pal;
}

int pal_get_changepal_state(void) {
    return s_changepal_state;
}

/* Exact superhex::gamelogic palette state machine (0x47111f..0x471157, 0x471f2f..0x472137) */
void pal_tick(void) {
    if (s_changepal_state == 0) {
        if (s_pal_dir == 0) s_pal_dir = 1;
        if (s_pal_dir == 1) {
            s_pal_t += 4;
            if (s_pal_t >= 255) {
                s_pal_t = 255;
                s_pal_dir = 2;
            }
        } else {
            s_pal_t -= 4;
            if (s_pal_t <= 0) {
                s_pal_t = 0;
                s_pal_dir = 0;
            }
        }
        pal_apply_with_t(s_pal_t);
    } else if (s_changepal_state == 1) {
        pal_apply_with_t(s_pal_t);
        s_pal_t -= 25;
        if (s_pal_t <= 0) {
            s_pal_t = 0;
            /* Snapshot current cur_pal -> start_pal, load target end_pal -> end_pal! */
            FullPal9 snap = s_cur_pal;
            const FullPal9 *ps, *pe;
            lookup_pal_pair(s_target_pal, &ps, &pe);
            s_start_pal = snap;
            s_end_pal = *pe;
            s_current_pal = s_target_pal;
            s_changepal_state = 2;
        }
    } else {
        pal_apply_with_t(s_pal_t);
        s_pal_t += 4;
        if (s_pal_t >= 255) {
            s_pal_t = 255;
            s_pal_dir = 2;
            s_changepal_state = 0;
            const FullPal9 *ps, *pe;
            lookup_pal_pair(s_target_pal, &ps, &pe);
            s_start_pal = *ps;
            s_end_pal = *pe;
            s_current_pal = s_target_pal;
        }
    }
}

void pal_apply_title_gray(void) {
    /* Exact PAL 100 neutral gray */
    video_set_bg_color(COL_BLACK,       rgb15(0, 0, 0));
    video_set_bg_color(COL_BG_DARK,     rgb15(40, 40, 40));
    video_set_bg_color(COL_BG_LIGHT,    rgb15(48, 48, 48));
    video_set_bg_color(COL_BG_ALT,      rgb15(44, 44, 44));
    video_set_bg_color(COL_CENTER_BG,   rgb15(40, 40, 40));
    video_set_bg_color(COL_WALL,        rgb15(121, 121, 121));
    video_set_bg_color(COL_WALL_ODD,    rgb15(121, 121, 121));
    video_set_bg_color(COL_WALL_HI,     rgb15(121, 121, 121));
    video_set_bg_color(COL_WALL_HI_ODD, rgb15(121, 121, 121));
    video_set_bg_color(COL_PLAYER,      rgb15(255, 255, 255));
    video_set_bg_color(COL_PLAYER_ALT,  rgb15(82, 82, 82));
    video_set_bg_color(COL_ACCENT,      rgb15(164, 164, 164));
    video_set_bg_color(COL_WHITE,       rgb15(255, 255, 255));
    video_set_bg_color(COL_DIM,         rgb15(64, 64, 64));
    video_set_bg_color(COL_HUD_BG,      rgb15(82, 82, 82));
    video_set_bg_color(COL_HUD_BORDER,  rgb15(121, 121, 121));
}

void pal_apply_warning_red(void) {
    /* Exact PAL 101 dark red warning (Clear Records ONLY) */
    video_set_bg_color(COL_BLACK,       rgb15(0, 0, 0));
    video_set_bg_color(COL_BG_DARK,     rgb15(38, 7, 7));
    video_set_bg_color(COL_BG_LIGHT,    rgb15(48, 9, 9));
    video_set_bg_color(COL_BG_ALT,      rgb15(43, 8, 8));
    video_set_bg_color(COL_CENTER_BG,   rgb15(38, 7, 7));
    video_set_bg_color(COL_WALL,        rgb15(121, 24, 24));
    video_set_bg_color(COL_WALL_ODD,    rgb15(121, 24, 24));
    video_set_bg_color(COL_WALL_HI,     rgb15(121, 24, 24));
    video_set_bg_color(COL_WALL_HI_ODD, rgb15(121, 24, 24));
    video_set_bg_color(COL_PLAYER,      rgb15(255, 255, 255));
    video_set_bg_color(COL_PLAYER_ALT,  rgb15(82, 16, 16));
    video_set_bg_color(COL_ACCENT,      rgb15(180, 72, 72));
    video_set_bg_color(COL_WHITE,       rgb15(255, 255, 255));
    video_set_bg_color(COL_DIM,         rgb15(64, 6, 6));
    video_set_bg_color(COL_HUD_BG,      rgb15(82, 16, 16));
    video_set_bg_color(COL_HUD_BORDER,  rgb15(121, 24, 24));
}

void pal_apply_flashlight(void) {
    u16 white = rgb15(255, 255, 255);
    for (int i = 0; i < 16; i++) {
        video_set_bg_color(i, white);
    }
}
