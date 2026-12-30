#ifndef AUDIO_H
#define AUDIO_H

#include "gba.h"
#include "audio_manifest.h"

/* Exact GBA 26,757.92 Hz TRUE STEREO: 280896 / 627 = 448 samples/frame exact (28 x 16B bursts) */
#define AUDIO_TIMER_RELOAD ((u16)(65536 + AUDIO_TIMER0_RELOAD))
#define MUSIC_NONE 0

void audio_init(void);
void audio_start_timer_synced(void);
void audio_play_music(int track_num_1to5, u32 start_sample, bool loop);
void audio_stop_music(void);
void audio_fadeout_music(void);
void audio_set_music_volume(int vol_0to10);
int  audio_get_music_volume(void);
void audio_set_sfx_volume(int vol_0to10);
int  audio_get_sfx_volume(void);
void audio_play_sfx(SfxId id);
void audio_play_sfx_priority(SfxId id, int channel);
u32  audio_get_music_sample(void);
u32  audio_get_music_frame60(void);
int  audio_get_music_track(void);

/* Called once per VBlank inside IRQ handler */
IWRAM_CODE void audio_vblank_update(void);

#endif
