#include "audio.h"

/*
 * TRUE HARDWARE STEREO GBA DIRECT SOUND ENGINE (26,757.92 Hz, 448 samples/frame):
 *   - DirectSound A -> LEFT speaker ONLY  (REG_SOUNDCNT_H bit 9)
 *   - DirectSound B -> RIGHT speaker ONLY (REG_SOUNDCNT_H bit 12)
 *   - 4-frame contiguous IWRAM ring buffers (4 x 448 B = 1,792 B per channel)
 *   - Timer 0 phase-locked to VBlank + half-FIFO offset (eliminates DMA wrap crackle!)
 *   - Track 5 (Secret Ending) streams stereo music3 L/R backwards after 78 silent frames!
 *   - Mono SFX (up to 2 voices) mixed cleanly into both L & R in pure ARM IWRAM!
 */
#define AUDIO_RING_SLOTS 4
#define AUDIO_WORDS_PER_FRAME (AUDIO_SAMPLES_PER_FRAME >> 2)
#define MUSIC5_LEADIN_FRAMES 78u

IWRAM_BSS static s8 s_left_buf[AUDIO_RING_SLOTS][AUDIO_SAMPLES_PER_FRAME] ALIGN(4);
IWRAM_BSS static s8 s_right_buf[AUDIO_RING_SLOTS][AUDIO_SAMPLES_PER_FRAME] ALIGN(4);
IWRAM_BSS static s8 s_sfx_tmp[AUDIO_SAMPLES_PER_FRAME] ALIGN(4);

/* Hand-written ARM IWRAM 32-bit word audio kernels (src/span_arm.s) */
extern void wait_cycles_arm(int loops);
extern void copy_words_arm(u32 *dst, const u32 *src, int words);
extern void copy_rev_words_arm(u32 *dst, const u32 *src_end, int words);
extern void scale_words_arm(u32 *dst, const u32 *src, int words, int vol_q8);
extern void mix_sfx2_arm(u32 *dst, const u32 *s0, const u32 *s1, int words);
extern void mix_sfx2_vol_arm(u32 *dst, const u32 *s0, const u32 *s1, int words, int vol_q8);

static inline u16 irq_save_disable(void) {
    u16 ime = REG_IME;
    REG_IME = 0;
    return ime;
}

static inline void irq_restore(u16 ime) {
    REG_IME = ime;
}

static int s_buf_idx = 0;
static bool s_timer_started = false;
static int s_user_music_vol = 10;   /* 0..10 */
static int s_user_sfx_vol = 10;     /* 0..10 */
static const u16 s_vol_lut[11] = { 0, 26, 51, 77, 102, 128, 154, 179, 205, 230, 256 };

/* Planar stereo music streaming state */
static const s8 *s_music_l = 0;
static const s8 *s_music_r = 0;
static u32 s_music_len = 0;
static u32 s_music_pos = 0;
static u32 s_music_leadin = 0;
static volatile u32 s_music_frame60 = 0;
static int s_music_track = 0;
static bool s_music_loop = true;
static bool s_music_reverse = false;
static bool s_music_playing = false;
static int s_music_fadein = 0;      /* 30 -> 0 linear fade-in */
static int s_music_fadeout = 0;     /* 46 -> 0 linear fade-out */

typedef struct {
    const s8 *data;
    u32 len;
    u32 pos;
    u8 active;
} SfxVoice;

static SfxVoice s_voices[2];

static inline void zero_buf(s8 *b) {
    u32 *w = (u32 *)b;
    for (int i = 0; i < (int)AUDIO_WORDS_PER_FRAME; i += 4) {
        w[i] = 0; w[i + 1] = 0; w[i + 2] = 0; w[i + 3] = 0;
    }
}

void audio_init(void) {
    /* Enable master sound hardware FIRST (required on real GBA) */
    REG_SOUNDCNT_X = 0x0080;
    REG_SOUNDCNT_L = 0;

    /*
     * TRUE STEREO DirectSound routing (GBATEK SOUNDCNT_H):
     *   DirectSound A: 100% vol, LEFT ONLY  (bit 9),  Timer 0, Reset FIFO A -> 0x0A04
     *   DirectSound B: 100% vol, RIGHT ONLY (bit 12), Timer 0, Reset FIFO B -> 0x9008
     */
    REG_SOUNDCNT_H = 0x000C | 0x0A00 | 0x9000;

    for (int i = 0; i < AUDIO_RING_SLOTS; i++) {
        zero_buf(s_left_buf[i]);
        zero_buf(s_right_buf[i]);
    }
    zero_buf(s_sfx_tmp);

    s_buf_idx = 0;
    s_timer_started = false;
    s_music_l = 0;
    s_music_r = 0;
    s_music_len = 0;
    s_music_pos = 0;
    s_music_leadin = 0;
    s_music_frame60 = 0;
    s_music_track = 0;
    s_music_loop = true;
    s_music_reverse = false;
    s_music_playing = false;
    s_music_fadein = 0;
    s_music_fadeout = 0;
    s_voices[0].active = 0;
    s_voices[1].active = 0;

    REG_DMA1CNT = 0;
    REG_DMA2CNT = 0;
    REG_DMA1DAD = REG_FIFO_A;
    REG_DMA2DAD = REG_FIFO_B;
    REG_TM0CNT_H = 0;
}

/*
 * Called right after the first VBlank in main():
 * Delays ~5,000 cycles (half a 16-sample FIFO burst @ 627 cy/sample = 10,032 cy)
 * so EVERY Timer 0 FIFO refill lands dead-center between VBlanks -> ZERO DMA wrap crackle!
 */
void audio_start_timer_synced(void) {
    if (s_timer_started) return;
    /* Wait ~5000 cycles from VBlank start before priming FIFO + starting Timer 0
     * (~4 cycles/iter in zero-waitstate ARM IWRAM: 1250 * 4 = 5000 cycles exact) */
    wait_cycles_arm(1250);

    REG_DMA1CNT = 0;
    REG_DMA1SAD = (u32)s_left_buf[0];
    REG_DMA1CNT = DMA_DST_FIXED | DMA_SRC_INC | DMA_REPEAT | DMA_32 | DMA_AT_FIFO | DMA_ENABLE;

    REG_DMA2CNT = 0;
    REG_DMA2SAD = (u32)s_right_buf[0];
    REG_DMA2CNT = DMA_DST_FIXED | DMA_SRC_INC | DMA_REPEAT | DMA_32 | DMA_AT_FIFO | DMA_ENABLE;

    REG_TM0CNT_H = 0;
    REG_TM0CNT_L = AUDIO_TIMER_RELOAD;
    REG_TM0CNT_H = TM_ENABLE;
    s_buf_idx = 1;
    s_timer_started = true;
}

void audio_play_music(int track_num_1to5, u32 start_sample, bool loop) {
    if (track_num_1to5 < 1 || track_num_1to5 > 5) {
        audio_stop_music();
        return;
    }

    u16 ime = irq_save_disable();
    s_music_playing = false;

    if (track_num_1to5 == 5) {
        /* Track 5 (Secret Ending) = 1.307s silence + stereo music3 streamed backwards! */
        AudioClip clip = audio_get_music(2); /* music3 */
        if (!clip.data || !clip.data_r || clip.len == 0) {
            s_music_fadein = 0;
            s_music_fadeout = 0;
            irq_restore(ime);
            return;
        }
        s_music_l = clip.data;
        s_music_r = clip.data_r;
        s_music_len = clip.len;
        s_music_pos = clip.len;
        s_music_leadin = MUSIC5_LEADIN_FRAMES;
        s_music_frame60 = 0;
        s_music_track = 5;
        s_music_loop = loop;
        s_music_reverse = true;
        s_music_fadein = 30;
        s_music_fadeout = 0;
        s_music_playing = true;
        irq_restore(ime);
        return;
    }

    AudioClip clip = audio_get_music(track_num_1to5 - 1);
    if (!clip.data || !clip.data_r || clip.len == 0) {
        s_music_fadein = 0;
        s_music_fadeout = 0;
        irq_restore(ime);
        return;
    }
    s_music_l = clip.data;
    s_music_r = clip.data_r;
    s_music_len = clip.len;
    if (start_sample >= s_music_len) start_sample %= s_music_len;
    u32 start_frame = start_sample / AUDIO_SAMPLES_PER_FRAME;
    s_music_pos = start_frame * AUDIO_SAMPLES_PER_FRAME;
    s_music_leadin = 0;
    s_music_frame60 = start_frame;
    s_music_track = track_num_1to5;
    s_music_loop = loop;
    s_music_reverse = false;
    s_music_fadein = 30;
    s_music_fadeout = 0;
    s_music_playing = true;
    irq_restore(ime);
}

void audio_stop_music(void) {
    u16 ime = irq_save_disable();
    s_music_playing = false;
    s_music_fadein = 0;
    s_music_fadeout = 0;
    irq_restore(ime);
}

void audio_fadeout_music(void) {
    u16 ime = irq_save_disable();
    if (s_music_playing && s_music_fadeout == 0) {
        s_music_fadeout = 46;
        s_music_fadein = 0;
    }
    irq_restore(ime);
}

void audio_set_music_volume(int vol_0to10) {
    if (vol_0to10 < 0) vol_0to10 = 0;
    if (vol_0to10 > 10) vol_0to10 = 10;
    s_user_music_vol = vol_0to10;
}

int audio_get_music_volume(void) {
    return s_user_music_vol;
}

void audio_set_sfx_volume(int vol_0to10) {
    if (vol_0to10 < 0) vol_0to10 = 0;
    if (vol_0to10 > 10) vol_0to10 = 10;
    s_user_sfx_vol = vol_0to10;
}

int audio_get_sfx_volume(void) {
    return s_user_sfx_vol;
}

void audio_play_sfx_priority(SfxId id, int channel) {
    if ((u32)id >= (u32)SFX_COUNT) return;
    if (channel < 0 || channel > 1) channel = 0;
    AudioClip clip = audio_get_sfx((int)id);
    if (!clip.data || clip.len == 0) return;
    u16 ime = irq_save_disable();
    s_voices[channel].data = clip.data;
    s_voices[channel].len = clip.len;
    s_voices[channel].pos = 0;
    s_voices[channel].active = 1;
    irq_restore(ime);
}

void audio_play_sfx(SfxId id) {
    if (!s_voices[0].active) audio_play_sfx_priority(id, 0);
    else audio_play_sfx_priority(id, 1);
}

u32 audio_get_music_sample(void) {
    return s_music_pos;
}

u32 audio_get_music_frame60(void) {
    return s_music_frame60;
}

int audio_get_music_track(void) {
    return s_music_playing ? s_music_track : 0;
}

IWRAM_CODE void audio_vblank_update(void) {
    if (!s_timer_started) return;

    int play_idx = s_buf_idx;
    int fill_idx = (play_idx + 1) & (AUDIO_RING_SLOTS - 1);
    s_buf_idx = fill_idx;

    if (play_idx == 0) {
        REG_DMA1CNT = 0;
        REG_DMA1SAD = (u32)s_left_buf[0];
        REG_DMA1CNT = DMA_DST_FIXED | DMA_SRC_INC | DMA_REPEAT | DMA_32 | DMA_AT_FIFO | DMA_ENABLE;

        REG_DMA2CNT = 0;
        REG_DMA2SAD = (u32)s_right_buf[0];
        REG_DMA2CNT = DMA_DST_FIXED | DMA_SRC_INC | DMA_REPEAT | DMA_32 | DMA_AT_FIFO | DMA_ENABLE;
    }

    s8 *lb = s_left_buf[fill_idx];
    s8 *rb = s_right_buf[fill_idx];
    bool has_music = false;

    /* 1. Fill stereo L + R music buffers (pure ARM 32-bit word kernels!) */
    if (s_music_playing && s_music_l && s_music_r && s_music_len > 0) {
        int mvol = 256;
        if (s_music_fadeout > 0) {
            mvol = (s_music_fadeout * 256) / 46;
            s_music_fadeout--;
            if (s_music_fadeout <= 0) {
                s_music_playing = false;
                mvol = 0;
            }
        } else if (s_music_fadein > 0) {
            mvol = ((31 - s_music_fadein) * 256) / 30;
            if (mvol > 256) mvol = 256;
            s_music_fadein--;
        }
        int eff_vol = (mvol * (int)s_vol_lut[s_user_music_vol]) >> 8;

        if (s_music_reverse) {
            if (s_music_leadin > 0) {
                s_music_leadin--;
                s_music_frame60++;
            } else if (s_music_pos < AUDIO_SAMPLES_PER_FRAME) {
                if (s_music_loop) {
                    s_music_pos = s_music_len;
                    s_music_leadin = MUSIC5_LEADIN_FRAMES;
                    s_music_frame60 = 0;
                } else {
                    s_music_playing = false;
                }
            } else if (eff_vol <= 0) {
                s_music_pos -= AUDIO_SAMPLES_PER_FRAME;
                s_music_frame60++;
                if (s_music_pos == 0 && !s_music_loop) s_music_playing = false;
            } else {
                copy_rev_words_arm((u32 *)lb, (const u32 *)(s_music_l + s_music_pos), (int)AUDIO_WORDS_PER_FRAME);
                copy_rev_words_arm((u32 *)rb, (const u32 *)(s_music_r + s_music_pos), (int)AUDIO_WORDS_PER_FRAME);
                if (eff_vol < 255) {
                    scale_words_arm((u32 *)lb, (const u32 *)lb, (int)AUDIO_WORDS_PER_FRAME, eff_vol);
                    scale_words_arm((u32 *)rb, (const u32 *)rb, (int)AUDIO_WORDS_PER_FRAME, eff_vol);
                }
                has_music = true;
                s_music_pos -= AUDIO_SAMPLES_PER_FRAME;
                s_music_frame60++;
                if (s_music_pos == 0) {
                    if (s_music_loop) { s_music_pos = s_music_len; s_music_frame60 = 0; }
                    else              { s_music_playing = false; }
                }
            }
        } else {
            u32 len = s_music_len;
            u32 pos = s_music_pos;
            if (pos + AUDIO_SAMPLES_PER_FRAME > len) {
                if (s_music_loop) {
                    pos = 0;
                    s_music_frame60 = 0;
                } else {
                    s_music_playing = false;
                    goto mix_sfx;
                }
            }

            if (eff_vol >= 255) {
                copy_words_arm((u32 *)lb, (const u32 *)(s_music_l + pos), (int)AUDIO_WORDS_PER_FRAME);
                copy_words_arm((u32 *)rb, (const u32 *)(s_music_r + pos), (int)AUDIO_WORDS_PER_FRAME);
                has_music = true;
            } else if (eff_vol > 0) {
                scale_words_arm((u32 *)lb, (const u32 *)(s_music_l + pos), (int)AUDIO_WORDS_PER_FRAME, eff_vol);
                scale_words_arm((u32 *)rb, (const u32 *)(s_music_r + pos), (int)AUDIO_WORDS_PER_FRAME, eff_vol);
                has_music = true;
            }
            pos += AUDIO_SAMPLES_PER_FRAME;
            s_music_frame60++;
            if (pos >= len) {
                if (s_music_loop) { pos = 0; s_music_frame60 = 0; }
                else              { s_music_playing = false; }
            }
            s_music_pos = pos;
        }
    }

mix_sfx:
    /* 2. Mix up to 2 mono SFX voices cleanly into both L & R channels */
    {
        bool v0 = s_voices[0].active != 0;
        bool v1 = s_voices[1].active != 0;
        const u32 *sfx_src = 0;

        if ((v0 || v1) && s_user_sfx_vol > 0) {
            if (v0 != v1) {
                SfxVoice *v = v0 ? &s_voices[0] : &s_voices[1];
                if (s_user_sfx_vol == 10) {
                    sfx_src = (const u32 *)(v->data + v->pos);
                } else {
                    scale_words_arm((u32 *)s_sfx_tmp, (const u32 *)(v->data + v->pos),
                                    (int)AUDIO_WORDS_PER_FRAME, (int)s_vol_lut[s_user_sfx_vol]);
                    sfx_src = (const u32 *)s_sfx_tmp;
                }
            } else {
                if (s_user_sfx_vol == 10) {
                    mix_sfx2_arm((u32 *)s_sfx_tmp,
                                 (const u32 *)(s_voices[0].data + s_voices[0].pos),
                                 (const u32 *)(s_voices[1].data + s_voices[1].pos),
                                 (int)AUDIO_WORDS_PER_FRAME);
                } else {
                    mix_sfx2_vol_arm((u32 *)s_sfx_tmp,
                                     (const u32 *)(s_voices[0].data + s_voices[0].pos),
                                     (const u32 *)(s_voices[1].data + s_voices[1].pos),
                                     (int)AUDIO_WORDS_PER_FRAME,
                                     (int)s_vol_lut[s_user_sfx_vol]);
                }
                sfx_src = (const u32 *)s_sfx_tmp;
            }
        }

        if (v0) { s_voices[0].pos += AUDIO_SAMPLES_PER_FRAME; if (s_voices[0].pos >= s_voices[0].len) s_voices[0].active = 0; }
        if (v1) { s_voices[1].pos += AUDIO_SAMPLES_PER_FRAME; if (s_voices[1].pos >= s_voices[1].len) s_voices[1].active = 0; }

        if (sfx_src) {
            if (has_music) {
                mix_sfx2_arm((u32 *)lb, (const u32 *)lb, sfx_src, (int)AUDIO_WORDS_PER_FRAME);
                mix_sfx2_arm((u32 *)rb, (const u32 *)rb, sfx_src, (int)AUDIO_WORDS_PER_FRAME);
            } else {
                copy_words_arm((u32 *)lb, sfx_src, (int)AUDIO_WORDS_PER_FRAME);
                copy_words_arm((u32 *)rb, sfx_src, (int)AUDIO_WORDS_PER_FRAME);
            }
        } else if (!has_music) {
            zero_buf(lb);
            zero_buf(rb);
        }
    }
}
