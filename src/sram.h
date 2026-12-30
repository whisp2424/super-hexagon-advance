#ifndef SRAM_H
#define SRAM_H

#include "gba.h"

#define NUM_STAGES      6
#define LEADERBOARD_MAX 5

typedef struct {
    u32  frames;      /* Survival time in 60fps frames */
    char name[4];     /* 3-char arcade initials + NUL */
} LeaderEntry;

typedef struct {
    u32 best_frames[NUM_STAGES];
    LeaderEntry board[NUM_STAGES][LEADERBOARD_MAX];
    u8  unlocked_hyper[3];
    u8  muted;
    u8  ending_seen;
    u8  save_100_active; /* Set when user activates 100% save toggle */
    u8  reverse_ab;      /* 0 = B:left A:right, 1 = A:left B:right */
    u8  music_vol;       /* 0..10 (0%..100%) */
    u8  sfx_vol;         /* 0..10 (0%..100%) */
} SaveData;

extern SaveData g_save;

void sram_load(void);
void sram_save(void);
void sram_reset(void);
void sram_apply_100_percent(void);
int  sram_insert_score(int stage, u32 frames, const char *initials); /* returns rank 0..4 or -1 */

#endif
