#include "sram.h"

#define SAVE_MAGIC   0x53485833u /* "SHX3" */
#define SAVE_VERSION 3u

SaveData g_save;

/* Exact Arcade / Local leaderboard defaults from gameclass::gameclass() (docs/polish-spec.md §5) */
static const char *const s_default_names[LEADERBOARD_MAX] = {
    "HEX", "PEN", "SQR", "TRI", "LIN"
};

static const u32 s_default_scores[NUM_STAGES][LEADERBOARD_MAX] = {
    { 3600, 2700, 180, 120, 60 },
    { 3600, 2700, 180, 120, 60 },
    { 3600, 2700, 180, 120, 60 },
    { 3600, 2700, 180, 120, 60 },
    { 3600, 2700, 180, 120, 60 },
    { 3600, 2700, 180, 120, 60 },
};

static u32 sram_checksum(const SaveData *d) {
    const u8 *p = (const u8 *)d;
    u32 h = 2166136261u;
    for (u32 i = 0; i < sizeof(SaveData); i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static void sram_write_bytes(u32 off, const void *src, u32 len) {
    const u8 *s = (const u8 *)src;
    for (u32 i = 0; i < len; i++) {
        SRAM_PTR[off + i] = s[i];
    }
}

static void sram_read_bytes(u32 off, void *dst, u32 len) {
    u8 *d = (u8 *)dst;
    for (u32 i = 0; i < len; i++) {
        d[i] = SRAM_PTR[off + i];
    }
}

static void set_name3(char dst[4], const char *src) {
    dst[0] = (src && src[0]) ? src[0] : 'A';
    dst[1] = (src && src[1]) ? src[1] : 'A';
    dst[2] = (src && src[2]) ? src[2] : 'A';
    dst[3] = '\0';
}

void sram_reset(void) {
    for (int s = 0; s < NUM_STAGES; s++) {
        g_save.best_frames[s] = 0;
        for (int i = 0; i < LEADERBOARD_MAX; i++) {
            g_save.board[s][i].frames = s_default_scores[s][i];
            set_name3(g_save.board[s][i].name, s_default_names[i]);
        }
    }
    g_save.unlocked_hyper[0] = 0;
    g_save.unlocked_hyper[1] = 0;
    g_save.unlocked_hyper[2] = 0;
    g_save.muted = 0;
    g_save.ending_seen = 0;
    g_save.save_100_active = 0;
    g_save.reverse_ab = 0;
    g_save.music_vol = 10;
    g_save.sfx_vol = 10;
}

void sram_apply_100_percent(void) {
    for (int s = 0; s < NUM_STAGES; s++) {
        if (g_save.best_frames[s] < 3600u) {
            g_save.best_frames[s] = 3600u + (u32)s * 120u;
        }
    }
    g_save.unlocked_hyper[0] = 1;
    g_save.unlocked_hyper[1] = 1;
    g_save.unlocked_hyper[2] = 1;
    g_save.ending_seen = 1;
    g_save.save_100_active = 1;
    sram_save();
}

int sram_insert_score(int stage, u32 frames, const char *initials) {
    if (stage < 0 || stage >= NUM_STAGES || frames == 0) return -1;
    int pos = -1;
    for (int i = 0; i < LEADERBOARD_MAX; i++) {
        if (frames > g_save.board[stage][i].frames) {
            pos = i;
            break;
        }
    }
    if (pos < 0) return -1;
    for (int i = LEADERBOARD_MAX - 1; i > pos; i--) {
        g_save.board[stage][i] = g_save.board[stage][i - 1];
    }
    g_save.board[stage][pos].frames = frames;
    set_name3(g_save.board[stage][pos].name, initials);
    sram_save();
    return pos;
}

void sram_load(void) {
    u32 magic = 0, version = 0, stored_chk = 0;
    SaveData tmp;
    sram_read_bytes(0, &magic, 4);
    sram_read_bytes(4, &version, 4);
    sram_read_bytes(8, &stored_chk, 4);
    sram_read_bytes(12, &tmp, sizeof(SaveData));

    if (magic == SAVE_MAGIC && version == SAVE_VERSION && stored_chk == sram_checksum(&tmp)) {
        g_save = tmp;
        for (int i = 0; i < NUM_STAGES; i++) {
            if (g_save.best_frames[i] > 60u * 60u * 60u) {
                g_save.best_frames[i] = 0;
            }
            for (int j = 0; j < LEADERBOARD_MAX; j++) {
                g_save.board[i][j].name[3] = '\0';
            }
        }
        g_save.muted = g_save.muted ? 1 : 0;
        g_save.ending_seen = g_save.ending_seen ? 1 : 0;
        g_save.save_100_active = g_save.save_100_active ? 1 : 0;
        g_save.reverse_ab = g_save.reverse_ab ? 1 : 0;
        if (g_save.music_vol > 10) g_save.music_vol = 10;
        if (g_save.sfx_vol > 10) g_save.sfx_vol = 10;
    } else {
        sram_reset();
    }
}

void sram_save(void) {
    u32 magic = SAVE_MAGIC;
    u32 version = SAVE_VERSION;
    u32 chk = sram_checksum(&g_save);
    sram_write_bytes(0, &magic, 4);
    sram_write_bytes(4, &version, 4);
    sram_write_bytes(8, &chk, 4);
    sram_write_bytes(12, &g_save, sizeof(SaveData));
}
