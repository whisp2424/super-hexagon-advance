#include "gba.h"
#include "raster.h"
#include "audio.h"
#include "obj_font.h"
#include "sram.h"
#include "game.h"

volatile u32 g_irq_vblank_count = 0;
void (*volatile g_irq_callback)(void) = 0;

static void on_vblank_irq(void) {
    audio_vblank_update();
}

int main(void) {
    /* Fast ROM waitstates + prefetch */
    REG_WAITCNT = 0x4317;

    /* Initialize subsystems */
    video_init();
    sram_load();
    obj_text_init();
    audio_init();
    game_init();

    /* Enable VBlank IRQ for tear-free frame pacing and lock-step audio */
    g_irq_callback = on_vblank_irq;
    REG_DISPSTAT = DSTAT_VBL_IRQ;
    REG_IE = IRQ_VBLANK;
    REG_IME = 1;

    /* Sync Timer 0 phase dead-center between VBlanks so DMA wraps NEVER crackle! */
    vblank_intr_wait();
    audio_start_timer_synced();

    u16 prev_keys = 0;

    for (;;) {
        /* Read keypad (active-low in hardware) */
        u16 raw = REG_KEYINPUT;
        u16 held = (u16)((~raw) & 0x03FF);
        u16 down = (u16)(held & ~prev_keys);
        prev_keys = held;

        /* Update game simulation (60 Hz) */
        game_update(held, down);

        /* Render into offscreen Mode 4 page */
        game_render();

        /* Wait for VBlank (BIOS SWI halt saves power and keeps exact 60Hz) */
        vblank_intr_wait();

        /* Flip Mode 4 framebuffer & flush OAM sprites cleanly inside VBlank */
        video_flip();
        obj_text_end();
    }

    return 0;
}
