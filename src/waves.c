#include "game.h"
#include "math_lut.h"

/*
 * Exact port of Terry Cavanagh's gameclass::generatewave(int) and
 * superhex::gamelogic() wave selection, speed ramps, morph timing, and
 * rotation mode progression from docs/levels-spec.md.
 *
 * All distances and thicknesses are EXACT ORIGINAL RAW INTEGERS:
 *   spawn base   = 4000
 *   standard bar = 200
 *   collision    = 145 - wall_speed <= dist <= 150
 */

#define SPAWN_BASE 4000

typedef struct {
    s8  lane;
    s16 dist;
    s16 thick;
} WaveWall;

static int  s_sides = 6;
static int  s_wave_index = 0;
static s32  s_wave_timer_q8 = 0;   /* Q8 frames remaining before next wave */
static int  s_wait_flag = 0;       /* pauses wave timer during 6<->5<->4 morph */
static int  s_morph_state = 0;     /* 0=idle, 1=shrinking, 2=growing */
static int  s_morph_frames = 0;
static int  s_side_morph_timer = 0;
static int  s_hyper_intro = 0;
static bool s_spinburst_trig = false;
static bool s_zoom_pulse_trig = false;
static bool s_sway_trig = false;
static bool s_rot_flip_trig = false;
static int  s_rot_mode = 1;
static int  s_wall_speed = 22;

int  waves_get_sides(void)      { return s_sides; }
void waves_set_sides(int sides) { s_sides = sides; }
int  waves_get_wave_index(void) { return s_wave_index; }
int  waves_get_rot_mode(void)   { return s_rot_mode; }

bool waves_consume_spinburst(void) {
    bool v = s_spinburst_trig;
    s_spinburst_trig = false;
    return v;
}

bool waves_consume_zoom_pulse(void) {
    bool v = s_zoom_pulse_trig;
    s_zoom_pulse_trig = false;
    return v;
}

bool waves_consume_sway(void) {
    bool v = s_sway_trig;
    s_sway_trig = false;
    return v;
}

bool waves_consume_rot_flip(void) {
    bool v = s_rot_flip_trig;
    s_rot_flip_trig = false;
    return v;
}

void waves_clear_all(void) {
    for (int i = 0; i < MAX_WALLS; i++) g_walls[i].active = 0;
    s_wait_flag = 0;
    s_wave_timer_q8 = 0;
}

void waves_spawn_solid_ring(int sides, s32 dist_raw, s32 width_raw) {
    for (int k = 0; k < sides; k++) {
        waves_spawn_wall(k, dist_raw, width_raw);
    }
}

void waves_spawn_wall(int side, s32 dist_raw, s32 width_raw) {
    for (int i = 0; i < MAX_WALLS; i++) {
        if (!g_walls[i].active) {
            g_walls[i].side = (s16)side;
            g_walls[i].dist = dist_raw;
            g_walls[i].width = width_raw;
            g_walls[i].active = 1;
            return;
        }
    }
}

static void add_enemy(int lane, int dist_off, int thick) {
    if (lane < 20) {
        int s = s_sides > 0 ? s_sides : 6;
        lane %= s;
        if (lane < 0) lane += s;
    }
    waves_spawn_wall(lane, SPAWN_BASE + dist_off, thick);
}

static void add_array_rot(const WaveWall *arr, int n, int rot, int mod_sides) {
    for (int i = 0; i < n; i++) {
        int l = arr[i].lane;
        if (l < 20 && mod_sides > 0) {
            l = (l + rot) % mod_sides;
        }
        add_enemy(l, arr[i].dist, arr[i].thick);
    }
}

void waves_on_sentinel(int lane) {
    if (lane == 20) {
        if (s_sides > 4) {
            s_sides--;
        }
        s_wait_flag = 0;
        s_morph_state = 0;
    } else if (lane == 21) {
        if (s_sides < 6) {
            s_sides++;
        }
        s_wait_flag = 0;
        s_morph_state = 0;
    } else if (lane == 22) {
        /* Exact binary (0x471d21): lane 22 triggers zoom pulse (game+0x53e0), NOT spinburst! */
        s_zoom_pulse_trig = true;
    }
}

/* Helper: emit a 6-sided ring skipping 1 or 2 lanes */
static void add_ring_skip1(int skip, int d, int thick, int r) {
    for (int i = 0; i < 6; i++) {
        if (i != skip) add_enemy((i + r) % 6, d, thick);
    }
}

static void add_ring_skip2(int s0, int s1, int d, int thick, int r) {
    for (int i = 0; i < 6; i++) {
        if (i != s0 && i != s1) add_enemy((i + r) % 6, d, thick);
    }
}

/* Exact wave 200 (also ring 2 of intro waves 90..95) */
static void emit_wave_200_ring(int d) {
    int r = rng_range(11);
    if (r <= 3)      { add_enemy(0,d,200); add_enemy(2,d,200); add_enemy(4,d,200); }
    else if (r <= 6) { add_enemy(1,d,200); add_enemy(3,d,200); add_enemy(5,d,200); }
    else if (r == 7) { add_enemy(0,d,200); add_enemy(1,d,200); add_enemy(2,d,200); add_enemy(4,d,200); }
    else if (r == 8) { add_enemy(1,d,200); add_enemy(3,d,200); add_enemy(4,d,200); add_enemy(5,d,200); }
    else if (r == 9) { add_enemy(1,d,200); add_enemy(2,d,200); add_enemy(3,d,200); add_enemy(4,d,200); add_enemy(5,d,200); }
    else             { add_enemy(0,d,200); add_enemy(1,d,200); add_enemy(2,d,200); add_enemy(4,d,200); add_enemy(5,d,200); }
}

/* Exact tables from docs/levels-spec.md §4 */
static const WaveWall W101[] = {
    {0,0,200},{1,0,200},{2,0,200},{4,0,200},{5,0,200},
    {3,1200,200},{4,1200,200},{5,1200,200},{1,1200,200},{2,1200,200},
    {0,2400,200},{1,2400,200},{2,2400,200},{4,2400,200},{5,2400,200},
};
static const WaveWall W102[] = {
    {0,0,200},{2,0,200},{4,0,200},
    {1,600,200},{3,600,200},{5,600,200},
    {0,1200,200},{2,1200,200},{4,1200,200},
    {1,1800,200},{3,1800,200},{5,1800,200},
    {0,2400,200},{2,2400,200},{4,2400,200},
    {1,3200,400},{4,3200,400},
};
static const WaveWall W103[] = {
    {22,-1000,1}, {0,0,3520},{3,0,3520},
    {1,0,300},{2,800,300},{1,1600,300},{2,2400,300},{1,3200,300},
    {4,0,300},{5,800,300},{4,1600,300},{5,2400,300},{4,3200,300},
};
static const WaveWall W104[] = {
    {22,-1000,1},
    {1,0,200},{2,0,200},{3,0,200},{4,0,200},{5,0,3010},
    {0,1400,200},{1,1400,200},{2,1400,200},{3,1400,200},
    {4,2800,200},{3,2800,200},{2,2800,200},{1,2800,200},
};
static const WaveWall W105[] = {
    {1,0,200},{2,0,400},{3,0,600},{4,0,800},{5,0,1000},
    {0,800,300},{1,1000,300},{2,1200,300},{3,1400,300},{4,1600,300},{5,1800,300},{0,2000,300},
    {1,2200,1100},{2,2400,900},{3,2600,700},{4,2800,500},{5,3000,300},
};
static const WaveWall W107[] = {
    {1,0,200},{2,0,800},{3,0,1400},{4,0,800},{5,0,200},
    {0,1000,1800},{1,1400,1600},{5,1400,1600},{2,2000,800},{4,2000,800},
};
static const WaveWall W108[] = {
    {1,0,200},{2,0,200},{3,0,200},{4,0,200},{5,0,200},
    {0,800,2400},{1,800,600},{2,1000,400},{4,1000,400},{5,800,600},
    {2,2000,400},{3,1800,1000},{4,2000,400},{1,2800,400},{5,2800,400},
};
static const WaveWall W109[] = {
    {1,0,300},{2,0,600},{4,0,300},{5,0,600},
    {0,600,300},{3,600,300},{1,900,300},{4,900,300},
    {2,1200,300},{5,1200,300},{3,1500,300},{0,1500,300},
    {4,1800,300},{1,1800,300},{5,2100,600},{2,2100,600},
    {0,2400,300},{3,2400,300},
};
static const WaveWall W110[] = {
    {5,0,300},{4,0,600},{2,0,300},{1,0,600},
    {0,600,300},{3,600,300},{5,900,300},{2,900,300},
    {4,1200,300},{1,1200,300},{3,1500,300},{0,1500,300},
    {2,1800,300},{5,1800,300},{1,2100,600},{4,2100,600},
    {0,2400,300},{3,2400,300},
};
static const WaveWall W111[] = {
    {22,-1000,1},{4,0,3200},
    {5,0,200},{0,0,200},{1,0,200},
    {1,600,200},{2,600,200},{3,600,200},
    {5,1200,200},{0,1200,200},{1,1200,200},
    {1,1800,200},{2,1800,200},{3,1800,200},
    {5,2400,200},{0,2400,200},{1,2400,200},
    {1,3000,200},{2,3000,200},{3,3000,200},
};
static const WaveWall W123[] = {
    {0,0,5400},{5,0,5400},
    {1,0,200},{2,0,200},{3,0,200},
    {2,1200,200},{3,1200,400},{4,1200,600},
    {1,2400,600},{2,2400,400},{3,2400,200},
    {2,3600,200},{3,3600,400},{4,3600,600},
    {1,4800,600},{2,4800,400},{3,4800,200},
};
static const WaveWall W600[] = {
    {0,0,400},{2,0,400},{4,0,400},{0,1200,400},{2,1200,400},{4,1200,400},
};
static const WaveWall W500[] = {
    {0,0,400},{1,0,800},{2,0,400},{3,1000,400},{4,1000,400},{2,1200,400},{0,1200,400},
};
static const WaveWall W501_A[] = {
    {0,0,200},{3,0,800},{2,0,800},{1,600,1400},{0,1200,800},{3,1800,200},
};
static const WaveWall W501_B[] = {
    {0,0,200},{1,0,800},{2,0,800},{3,600,1400},{0,1200,800},{1,1800,200},
};

static int generate_wave(int id) {
    int r6 = rng_range(6);
    int raw_timer = 60;

    switch (id) {
        /* Intro waves 90..95 */
        case 90: case 91: case 92: case 93: case 94: case 95: {
            static const int d0_tab[6] = { -700, -565, 50, -50, -50, 375 };
            int d0 = d0_tab[id - 90];
            int r0 = rng_range(6), r1 = rng_range(6);
            add_enemy(r0, d0, 200); add_enemy((r0 + 3) % 6, d0, 200);
            add_enemy(r1, d0 + 1000, 200); add_enemy((r1 + 2) % 6, d0 + 1000, 200); add_enemy((r1 + 4) % 6, d0 + 1000, 200);
            emit_wave_200_ring(d0 + 2000);
            raw_timer = 200;
            break;
        }
        case 101: add_array_rot(W101, sizeof(W101)/sizeof(W101[0]), r6, 6); raw_timer = 200; break;
        case 102: add_array_rot(W102, sizeof(W102)/sizeof(W102[0]), r6, 6); raw_timer = 220; break;
        case 103: add_array_rot(W103, sizeof(W103)/sizeof(W103[0]), r6, 6); raw_timer = 240; break;
        case 104: add_array_rot(W104, sizeof(W104)/sizeof(W104[0]), r6, 6); raw_timer = 240; break;
        case 105: add_array_rot(W105, sizeof(W105)/sizeof(W105[0]), r6, 6); raw_timer = 300; break;
        case 107: add_array_rot(W107, sizeof(W107)/sizeof(W107[0]), r6, 6); raw_timer = 200; break;
        case 108: add_array_rot(W108, sizeof(W108)/sizeof(W108[0]), r6, 6); raw_timer = 200; break;
        case 109: add_array_rot(W109, sizeof(W109)/sizeof(W109[0]), r6, 6); raw_timer = 180; break;
        case 110: add_array_rot(W110, sizeof(W110)/sizeof(W110[0]), r6, 6); raw_timer = 180; break;
        case 111: add_array_rot(W111, sizeof(W111)/sizeof(W111[0]), r6, 6); raw_timer = 200; break;
        case 112:
            add_enemy(22, -1000, 1);
            for (int k = 0; k < 6; k++) add_ring_skip1(k, k * 600, 200, r6);
            raw_timer = 200;
            break;
        case 113:
            add_enemy(22, -1000, 1);
            for (int k = 0; k < 6; k++) add_ring_skip1((6 - k) % 6, k * 600, 200, r6);
            raw_timer = 200;
            break;
        case 120: {
            static const s8 o0[6] = {0,2,1,0,2,1}, o1[6] = {3,5,4,3,5,4};
            for (int k = 0; k < 6; k++) add_ring_skip2(o0[k], o1[k], k * 600, 200, r6);
            raw_timer = 200;
            break;
        }
        case 121: {
            static const s8 o0[6] = {0,1,2,0,1,2}, o1[6] = {3,4,5,3,4,5};
            for (int k = 0; k < 6; k++) add_ring_skip2(o0[k], o1[k], k * 600, 200, r6);
            raw_timer = 200;
            break;
        }
        case 123: add_array_rot(W123, sizeof(W123)/sizeof(W123[0]), r6, 6); raw_timer = 350; break;
        case 125: {
            static const s8 o0[6] = {0,2,1,2,0,1}, o1[6] = {3,5,4,5,3,4};
            for (int k = 0; k < 6; k++) add_ring_skip2(o0[k], o1[k], k * 600, 200, r6);
            raw_timer = 220;
            break;
        }
        case 600: add_array_rot(W600, sizeof(W600)/sizeof(W600[0]), 0, 6); raw_timer = 120; break;

        /* Mini filler waves 200..202 */
        case 200: emit_wave_200_ring(0); raw_timer = 60; break;
        case 201:
            add_enemy(r6, 0, 400); add_enemy((r6 + 2) % 6, 0, 400); add_enemy((r6 + 4) % 6, 0, 400);
            raw_timer = 60;
            break;
        case 202: {
            int r0 = rng_range(4);
            if (r0 == 0) {
                add_enemy(r6, 0, 200); add_enemy(r6, 400, 200);
                add_enemy((r6+3)%6, 0, 200); add_enemy((r6+3)%6, 400, 200);
                raw_timer = 70;
            } else if (r0 == 1) {
                add_ring_skip1(0, 0, 200, r6); raw_timer = 60;
            } else if (r0 == 2) {
                add_enemy(r6,0,200); add_enemy((r6+2)%6,0,200); add_enemy((r6+4)%6,0,200);
                add_enemy(r6,400,200); add_enemy((r6+2)%6,400,200); add_enemy((r6+4)%6,400,200);
                raw_timer = 60;
            } else {
                add_ring_skip2(3, 5, 0, 200, r6); raw_timer = 60;
            }
            break;
        }

        /* 5-sided waves */
        case 300: {
            int r0 = rng_range(5), rr = rng_range(5);
            if (r0 == 0) { add_enemy(rr,0,200); add_enemy(rr,400,200); add_enemy((rr+3)%5,0,200); add_enemy((rr+3)%5,400,200); raw_timer = 70; }
            else if (r0 == 1) { for (int i=1;i<5;i++) add_enemy((i+rr)%5,0,200); raw_timer = 60; }
            else if (r0 == 2) { add_enemy(rr,0,200); add_enemy((rr+2)%5,0,200); add_enemy((rr+4)%5,0,200); add_enemy(rr,400,200); add_enemy((rr+2)%5,400,200); add_enemy((rr+4)%5,400,200); raw_timer = 60; }
            else if (r0 == 3) { add_enemy(rr,0,200); add_enemy((rr+1)%5,0,200); add_enemy((rr+2)%5,0,200); add_enemy((rr+4)%5,0,200); raw_timer = 60; }
            else {
                for (int k=0;k<3;k++) {
                    int skip = (k==1) ? 0 : 3;
                    for (int i=0;i<5;i++) if (i!=skip) add_enemy((i+rr)%5, k*1000, 200);
                }
                raw_timer = 160;
            }
            break;
        }
        case 500: add_array_rot(W500, sizeof(W500)/sizeof(W500[0]), rng_range(5), 5); raw_timer = 120; break;

        /* 4-sided waves */
        case 301: {
            int r0 = rng_range(5), rr = rng_range(4);
            if (r0 == 0) { add_enemy(rr,0,200); add_enemy(rr,400,200); add_enemy((rr+2)%4,0,200); add_enemy((rr+2)%4,400,200); raw_timer = 70; }
            else if (r0 == 1) { add_enemy(rr,0,200); add_enemy((rr+2)%4,600,200); add_enemy((rr+1)%4,0,200); add_enemy((rr+3)%4,0,200); raw_timer = 85; }
            else if (r0 == 2) { add_enemy(rr,0,200); add_enemy((rr+1)%4,0,200); add_enemy((rr+2)%4,0,200); add_enemy((rr+1)%4,600,200); add_enemy((rr+2)%4,600,200); add_enemy((rr+3)%4,600,200); raw_timer = 85; }
            else if (r0 == 3) { add_enemy(rr,0,200); add_enemy((rr+1)%4,0,200); add_enemy((rr+2)%4,0,200); raw_timer = 60; }
            else {
                for (int k=0;k<5;k++) {
                    int skip = (k&1) ? 1 : 3;
                    for (int i=0;i<4;i++) if (i!=skip) add_enemy((i+rr)%4, k*1000, 200);
                }
                raw_timer = 250;
            }
            break;
        }
        case 501:
            if (rng_range(100) <= 50) add_array_rot(W501_A, sizeof(W501_A)/sizeof(W501_A[0]), rng_range(4), 4);
            else                      add_array_rot(W501_B, sizeof(W501_B)/sizeof(W501_B[0]), rng_range(4), 4);
            raw_timer = 160;
            break;

        /* Morph transition waves 400..407 (wait_flag=1 until sentinel arrives) */
        case 400:
            add_enemy(20, 0, 1);
            add_enemy(0,800,200); add_enemy(1,800,200); add_enemy(2,800,200); add_enemy(4,800,200);
            s_wait_flag = 1; raw_timer = 5;
            break;
        case 401:
            add_enemy(20, 0, 1);
            add_enemy(0,800,200); add_enemy(2,800,200); add_enemy(3,800,200); add_enemy(4,800,200);
            s_wait_flag = 1; raw_timer = 5;
            break;
        case 402: case 403:
            add_enemy(20, 0, 1);
            add_enemy(0,800,200); add_enemy(1,800,200); add_enemy(2,800,200); add_enemy(4,800,200);
            s_wait_flag = 1; raw_timer = 5;
            break;
        case 406:
            add_enemy(21, 0, 1);
            for (int k=0;k<3;k++) for (int i=0;i<4;i++) add_enemy(i, 800+k*400, 200);
            s_wait_flag = 1; raw_timer = 5;
            break;
        case 407:
            add_enemy(21, 0, 1);
            for (int k=0;k<3;k++) for (int i=0;i<5;i++) add_enemy(i, 800+k*400, 200);
            s_wait_flag = 1; raw_timer = 5;
            break;

        /* Wave 1000: solid 6-lane wall (Hyper Hexagonest 60s win trigger) */
        case 1000:
            for (int i = 0; i < 6; i++) add_enemy(i, 0, 200);
            raw_timer = 60;
            break;

        /* Wave 1001: Secret Ending concentric pure-white hexagonal rings (0x3e9) */
        case 1001:
            for (int i = 0; i < 6; i++) waves_spawn_wall(i, SPAWN_BASE, 200);
            raw_timer = 50; /* unscaled 50 frames (0.833s) in caller */
            break;

        default:
            emit_wave_200_ring(0);
            raw_timer = 60;
            break;
    }

    return raw_timer;
}

static int pick_diff_rot(int prev, int base) {
    int n = base + rng_range(2);
    if (n == prev) n = base + ((n - base) ^ 1);
    return n;
}

void waves_reset(int stage, int sides) {
    for (int i = 0; i < MAX_WALLS; i++) g_walls[i].active = 0;
    s_sides = sides;
    s_wait_flag = 0;
    s_morph_state = 0;
    s_morph_frames = 0;
    s_side_morph_timer = 0;
    s_spinburst_trig = false;
    s_zoom_pulse_trig = false;
    s_sway_trig = false;
    s_rot_flip_trig = false;
    s_wave_timer_q8 = 0;

    /* Exact initial wave_index, wall_speed, and rot_mode from docs/levels-spec.md §1–2 */
    switch (stage) {
        case STAGE_HEXAGON:          s_wave_index = 0;  s_wall_speed = 22; s_rot_mode = rng_range(2);     s_hyper_intro = 0; break;
        case STAGE_HEXAGONER:        s_wave_index = 0;  s_wall_speed = 24; s_rot_mode = rng_range(2);     s_hyper_intro = 0; break;
        case STAGE_HEXAGONEST:       s_wave_index = 0;  s_wall_speed = 35; s_rot_mode = 2 + rng_range(2); s_hyper_intro = 0; break;
        case STAGE_HYPER_HEXAGON:    s_wave_index = 31; s_wall_speed = 33; s_rot_mode = 4 + rng_range(2); s_hyper_intro = 1; break;
        case STAGE_HYPER_HEXAGONER:  s_wave_index = 51; s_wall_speed = 33; s_rot_mode = 4 + rng_range(2); s_hyper_intro = 1; break;
        case STAGE_HYPER_HEXAGONEST: s_wave_index = 51; s_wall_speed = 40; s_rot_mode = 4 + rng_range(2); s_hyper_intro = 1; break;
        default:                     s_wave_index = 0;  s_wall_speed = 22; s_rot_mode = 1;                s_hyper_intro = 0; break;
    }
}

/* Exact gameclass::changetostage(int target) @ 0x440dc0..0x4410f8 */
void waves_escalate_to_hyper(int new_base_stage) {
    waves_clear_all();
    s_sides = 6;
    s_wait_flag = 0;
    s_morph_state = 0;
    s_morph_frames = 0;
    s_side_morph_timer = 0;
    s_spinburst_trig = false;
    s_zoom_pulse_trig = false;
    s_sway_trig = false;
    s_rot_flip_trig = false;
    s_wave_timer_q8 = 0;
    s_wave_index = 51;
    s_hyper_intro = 1;
    s_wall_speed = (new_base_stage == 2) ? 40 : 33;
    s_rot_mode = pick_diff_rot(s_rot_mode, 4);
}

void waves_update(int stage, s32 *wall_speed_out, int *rot_mode_out, u32 survive_frames) {
    *wall_speed_out = s_wall_speed;
    *rot_mode_out = s_rot_mode;

    if (s_wait_flag) {
        return;
    }

    s_wave_timer_q8 -= 256;
    if (s_wave_timer_q8 > 0) {
        return;
    }

    int base_stage = g_stages[stage].base_stage;
    bool is_hyper = g_stages[stage].is_hyper != 0;
    /* Hyper stages start in effective elapsed >= 3600 tier */
    u32 eff_elapsed = survive_frames + (is_hyper ? 3600u : 0u);

    /* Exact wall_speed ramp (+1 per wave trigger) */
    if (base_stage == 0) {
        if (eff_elapsed > 3600u)      { if (s_wall_speed < 33) s_wall_speed++; }
        else if (s_wave_index >= 30)  { if (s_wall_speed < 28) s_wall_speed++; }
        else if (s_wave_index >= 12)  { if (s_wall_speed < 25) s_wall_speed++; }
    } else if (base_stage == 1) {
        if (eff_elapsed > 3600u)      { if (s_wall_speed < 33) s_wall_speed++; }
        else if (s_wave_index >= 12)  { if (s_wall_speed < 28) s_wall_speed++; }
    } else {
        if (eff_elapsed > 3600u)      s_wall_speed = 40;
        else                          s_wall_speed = 35;
    }

    /* Exact rotation mode updates (with beat_pulse=12 trigger on flip!) */
    if (s_wave_index == 5) {
        s_rot_mode = pick_diff_rot(s_rot_mode, base_stage == 2 ? 2 : 0);
        s_rot_flip_trig = true;
    } else if (s_wave_index > 5 && (s_wave_index % 4 == 0)) {
        if (base_stage == 2) {
            if (eff_elapsed > 7200u)      s_rot_mode = pick_diff_rot(s_rot_mode, 8);
            else if (eff_elapsed > 3600u) s_rot_mode = pick_diff_rot(s_rot_mode, 6);
            else                          s_rot_mode = pick_diff_rot(s_rot_mode, 4);
        } else {
            if (eff_elapsed > 3600u) s_rot_mode = pick_diff_rot(s_rot_mode, 4);
            else                     s_rot_mode = pick_diff_rot(s_rot_mode, 2);
        }
        s_rot_flip_trig = true;
    }

    int chosen_id = 200;
    bool unscaled_timer = false;

    if (base_stage == 0) {
        /* STAGE 0 (HEXAGON) & STAGE 3 (HYPER HEXAGON) */
        if (s_wave_index == 0 || s_hyper_intro > 0) {
            chosen_id = s_hyper_intro > 0 ? 93 : 90;
            s_hyper_intro = 0;
        } else if (s_wave_index > 0 && (s_wave_index % 4 == 0) && s_sides == 6) {
            chosen_id = 101;
        } else if (s_wave_index <= 5) {
            chosen_id = 200;
        } else if (s_wave_index <= 11) {
            s_side_morph_timer = 5;
            if (rng_range(100) <= 10) {
                int r3 = rng_range(3);
                if (r3 == 0) chosen_id = 103;
                else if (r3 == 1) chosen_id = 107;
                else chosen_id = (s_wall_speed < 26) ? 105 : 108;
            } else {
                chosen_id = 200;
            }
        } else {
            s_side_morph_timer++;
            if (s_side_morph_timer >= 4) {
                s_side_morph_timer = 0;
                if (s_sides == 6)      chosen_id = (rng_range(100) <= 50) ? 401 : 400;
                else if (s_sides == 5) chosen_id = (rng_range(100) <= 50) ? 407 : ((rng_range(100) <= 50) ? 403 : 402);
                else                   chosen_id = 406;
            } else if (s_sides == 6) {
                if (rng_range(100) <= 30) {
                    int r3 = rng_range(3);
                    if (r3 == 0) chosen_id = 103;
                    else if (r3 == 1) chosen_id = 107;
                    else if (s_wall_speed < 26) chosen_id = 105;
                    else if (eff_elapsed > 3600u && rng_range(100) <= 50) chosen_id = (rng_range(100) <= 50) ? 120 : 121;
                    else chosen_id = 108;
                } else {
                    chosen_id = 202;
                }
            } else if (s_sides == 5) {
                chosen_id = (rng_range(100) <= 80) ? 300 : 500;
            } else {
                chosen_id = (rng_range(100) <= 80) ? 301 : 501;
            }
        }
    } else if (base_stage == 1) {
        /* STAGE 1 (HEXAGONER) & STAGE 4 (HYPER HEXAGONER) */
        if (s_wave_index == 0 || s_hyper_intro > 0) {
            chosen_id = s_hyper_intro > 0 ? 94 : 91;
            s_hyper_intro = 0;
        } else if (s_wave_index > 0 && (s_wave_index % 20 == 0)) {
            s_zoom_pulse_trig = true;
            int r4 = rng_range(4);
            if (r4 == 0) chosen_id = 101;
            else if (r4 == 1) chosen_id = 103;
            else if (r4 == 2) chosen_id = 108;
            else chosen_id = (rng_range(100) <= 50) ? 112 : 113;
        } else if (s_wave_index > 0 && (s_wave_index % 4 == 0)) {
            chosen_id = 101;
        } else if (s_wave_index == 1) {
            int r5 = rng_range(5);
            if (r5 == 0) chosen_id = 101;
            else if (r5 == 1) chosen_id = 103;
            else if (r5 == 2) chosen_id = 104;
            else if (r5 == 3) chosen_id = 111;
            else chosen_id = (rng_range(100) <= 50) ? 112 : 113;
        } else if (s_wave_index <= 5) {
            chosen_id = 200;
        } else if (s_wave_index <= 11) {
            if (rng_range(100) <= 20) {
                int r5 = rng_range(5);
                if (r5 == 0) chosen_id = 101;
                else if (r5 == 1) chosen_id = 103;
                else if (r5 == 2) chosen_id = 104;
                else if (r5 == 3) chosen_id = 111;
                else chosen_id = (rng_range(100) <= 50) ? 112 : 113;
            } else {
                chosen_id = 200;
            }
        } else if (s_wave_index <= 24) {
            if (rng_range(100) <= 30) {
                static const s16 p4[4] = { 101, 103, 104, 108 };
                chosen_id = p4[rng_range(4)];
            } else {
                chosen_id = (rng_range(100) <= 50) ? 200 : 201;
            }
        } else if (s_wave_index <= 49) {
            if (rng_range(100) <= 40) {
                static const s16 p4[4] = { 101, 102, 104, 108 };
                chosen_id = p4[rng_range(4)];
            } else {
                chosen_id = 201;
            }
        } else {
            if (rng_range(100) > 60) {
                chosen_id = (rng_range(100) <= 50) ? 201 : 202;
            } else {
                int n = (eff_elapsed > 3600u) ? 6 : 5;
                int r = rng_range(n);
                if (r == 0) chosen_id = 101;
                else if (r == 1) chosen_id = 102;
                else if (r == 2) chosen_id = 107;
                else if (r == 3) chosen_id = 108;
                else if (r == 4) chosen_id = (rng_range(100) <= 50) ? 109 : 110;
                else chosen_id = (rng_range(100) <= 50) ? 103 : 123;
            }
        }
    } else {
        /* STAGE 2 (HEXAGONEST) & STAGE 5 (HYPER HEXAGONEST):
         * Exact binary (0x472e41 / 0x473162): triggers spinburst, NEVER sway! */
        if (s_wave_index == 12 || s_wave_index == 24 || s_wave_index == 48 ||
            (eff_elapsed > 8000u && (s_wave_index % 5 == 0))) {
            s_spinburst_trig = true;
        }
        if (s_wave_index == 0 || s_hyper_intro > 0) {
            chosen_id = s_hyper_intro > 0 ? 95 : 92;
            s_hyper_intro = 0;
        } else if (s_wave_index > 0 && (s_wave_index % 20 == 0)) {
            s_zoom_pulse_trig = true;
            static const s16 p4[4] = { 101, 102, 104, 108 };
            chosen_id = p4[rng_range(4)];
        } else if (s_wave_index > 0 && (s_wave_index % 4 == 0)) {
            chosen_id = 101;
        } else if (s_wave_index <= 5) {
            chosen_id = 200;
        } else if (s_wave_index <= 11) {
            if (rng_range(100) <= 20) {
                static const s16 p4[4] = { 101, 102, 104, 108 };
                chosen_id = p4[rng_range(4)];
            } else {
                chosen_id = 200;
            }
        } else if (s_wave_index <= 24) {
            if (rng_range(100) <= 30) {
                int r5 = rng_range(5);
                if (r5 < 4) { static const s16 p4[4] = { 101, 102, 104, 108 }; chosen_id = p4[r5]; }
                else chosen_id = (rng_range(100) <= 50) ? 110 : 109;
            } else {
                chosen_id = (rng_range(100) <= 50) ? 200 : 201;
            }
        } else if (s_wave_index <= 49) {
            if (rng_range(100) <= 40) {
                int r4 = rng_range(4);
                if (r4 == 0) chosen_id = 101;
                else if (r4 == 1) chosen_id = 102;
                else if (r4 == 2) chosen_id = 108;
                else chosen_id = (rng_range(100) <= 50) ? 110 : 109;
            } else {
                chosen_id = 201;
            }
        } else {
            if (rng_range(100) > 60) {
                chosen_id = (rng_range(100) <= 50) ? 201 : 202;
            } else {
                int n = (eff_elapsed > 7200u) ? 7 : ((eff_elapsed > 3600u) ? 4 : 3);
                int r = rng_range(n);
                if (r == 0) chosen_id = 101;
                else if (r == 1) chosen_id = 102;
                else if (r == 2) chosen_id = (rng_range(100) <= 50) ? 110 : 109;
                else if (r == 3) chosen_id = 125;
                else if (r == 4) chosen_id = (rng_range(100) <= 50) ? 113 : 112;
                else if (r == 5) chosen_id = (rng_range(100) <= 50) ? 600 : 120;
                else chosen_id = (rng_range(100) <= 50) ? 103 : 123;
            }
        }
    }

    int raw_timer = generate_wave(chosen_id);
    if (!unscaled_timer && s_wall_speed > 0) {
        /* Exact formula: wave_timer = (raw_timer * 20.0) / wall_speed (in Q8 frames) */
        s_wave_timer_q8 = (raw_timer * 20 * 256) / s_wall_speed;
    } else {
        s_wave_timer_q8 = raw_timer * 256;
    }

    s_wave_index++;
    *wall_speed_out = s_wall_speed;
    *rot_mode_out = s_rot_mode;
}

/* Exact Secret Ending wave spawner matching superhex::gamelogic() @ 0x47154a..0x47427d */
void waves_update_ending(u32 elapsed_ms, int sides, int morph_state, s32 wall_speed) {
    s_sides = sides;
    if (elapsed_ms >= 163500u) {
        return; /* Let remaining concentric rings finish collapsing into center */
    }
    s_wave_timer_q8 -= 256;
    if (s_wave_timer_q8 > 0) {
        return;
    }

    int chosen_id = 200;
    bool unscaled = false;

    if (elapsed_ms < 24500u) {
        chosen_id = 200;
    } else if (elapsed_ms < 35500u) {
        if (rng_range(100) > 60) {
            chosen_id = (rng_range(100) <= 50) ? 202 : 201;
        } else {
            static const s16 p[8] = { 101, 102, 107, 108, 120, 121, 125, 600 };
            chosen_id = p[rng_range(8)];
        }
    } else if (elapsed_ms < 46500u) {
        if (rng_range(100) > 60) {
            chosen_id = (rng_range(100) <= 50) ? 202 : 201;
        } else {
            static const s16 p[4] = { 101, 102, 109, 110 };
            chosen_id = p[rng_range(4)];
        }
    } else if (elapsed_ms < 68600u) {
        int r = rng_range(6);
        if (r == 0) chosen_id = 101;
        else if (r == 1) chosen_id = 102;
        else if (r == 2) chosen_id = 107;
        else if (r == 3) chosen_id = 108;
        else if (r == 4) chosen_id = (rng_range(100) <= 50) ? 109 : 110;
        else chosen_id = 123;
    } else if (elapsed_ms < 96200u) {
        int r = rng_range(6);
        if (r == 0) chosen_id = 101;
        else if (r == 1) chosen_id = 107;
        else if (r == 2) chosen_id = 108;
        else if (r == 3) chosen_id = (rng_range(100) <= 50) ? 111 : 112;
        else if (r == 4) chosen_id = 120;
        else chosen_id = 200;
    } else if (elapsed_ms < 140000u) {
        int eff_sides = sides - (morph_state == 1 ? 1 : 0);
        if (eff_sides == 6) {
            if (rng_range(100) <= 30) {
                static const s16 p[5] = { 105, 107, 108, 120, 121 };
                chosen_id = p[rng_range(5)];
            } else {
                chosen_id = 202;
            }
        } else if (eff_sides == 5) {
            chosen_id = (rng_range(100) <= 80) ? 300 : 500;
        } else {
            chosen_id = (rng_range(100) <= 80) ? 301 : 501;
        }
    } else if (elapsed_ms < 151300u) {
        chosen_id = 202;
    } else {
        chosen_id = 1001;
        unscaled = true;
    }

    int raw_timer = generate_wave(chosen_id);
    if (unscaled) {
        s_wave_timer_q8 = raw_timer * 256; /* exact 50f = 0.833s for concentric rings */
    } else if (wall_speed > 0) {
        s_wave_timer_q8 = (raw_timer * 20 * 256) / wall_speed;
    } else {
        s_wave_timer_q8 = raw_timer * 256;
    }
}
