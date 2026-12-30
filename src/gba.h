#ifndef GBA_H
#define GBA_H

#include <stdint.h>
#include <stdbool.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint64_t u64;
typedef volatile u8  vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;

#define IWRAM_CODE __attribute__((section(".iwram"), target("arm"), noinline))
#define IWRAM_DATA __attribute__((section(".iwram_data")))
#define IWRAM_BSS  __attribute__((section(".iwram_bss")))
#define EWRAM_DATA __attribute__((section(".ewram")))
#define ALIGN(n)   __attribute__((aligned(n)))

/* Screen dimensions */
#define SCREEN_W 240
#define SCREEN_H 160

/* Memory regions */
#define MEM_IO     0x04000000
#define MEM_PAL    0x05000000
#define MEM_VRAM   0x06000000
#define MEM_OAM    0x07000000
#define MEM_SRAM   0x0E000000

/* Display registers */
#define REG_DISPCNT  (*(vu16 *)(MEM_IO + 0x0000))
#define REG_DISPSTAT (*(vu16 *)(MEM_IO + 0x0004))
#define REG_VCOUNT   (*(vu16 *)(MEM_IO + 0x0006))

#define DCNT_MODE4      0x0004
#define DCNT_PAGE       0x0010
#define DCNT_BG2        0x0400
#define DCNT_OBJ        0x1000
#define DCNT_OBJ_1D     0x0040

#define DSTAT_VBL_IRQ   0x0008

/* Palettes & VRAM (Mode 4 double-buffered) */
#define PAL_BG_MEM   ((vu16 *)(MEM_PAL + 0x000))
#define PAL_OBJ_MEM  ((vu16 *)(MEM_PAL + 0x200))
#define VRAM_PAGE0   ((u16 *)(MEM_VRAM + 0x0000))
#define VRAM_PAGE1   ((u16 *)(MEM_VRAM + 0xA000))
#define VRAM_OBJ_TILES ((u32 *)(MEM_VRAM + 0x14000)) /* tiles 512..1023 (16 KB) */

/* OAM */
typedef struct {
    u16 attr0;
    u16 attr1;
    u16 attr2;
    s16 fill;
} ObjAttr;
#define OAM_MEM ((ObjAttr *)MEM_OAM)

#define ATTR0_Y(y)       ((u16)((y) & 0x00FF))
#define ATTR0_HIDE       0x0200
#define ATTR0_4BPP       0x0000
#define ATTR0_SQUARE     0x0000
#define ATTR0_WIDE       0x4000
#define ATTR0_TALL       0x8000
#define ATTR0_AFFINE     0x0100
#define ATTR0_AFFINE_DBL 0x0300

#define ATTR1_X(x)       ((u16)((x) & 0x01FF))
#define ATTR1_SIZE_8     0x0000
#define ATTR1_SIZE_16    0x4000
#define ATTR1_SIZE_32    0x8000
#define ATTR1_SIZE_64    0xC000
#define ATTR1_AFF_IDX(n) ((u16)(((n) & 0x1F) << 9))

#define ATTR2_ID(id)     ((u16)((id) & 0x03FF))
#define ATTR2_PRIO(p)    ((u16)(((p) & 0x3) << 10))
#define ATTR2_PALBANK(p) ((u16)(((p) & 0xF) << 12))

/* Color helper (8-bit RGB -> BGR555) */
static inline u16 rgb15(int r, int g, int b) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static inline u16 lerp_rgb15(u16 c0, u16 c1, int t256) {
    if (t256 <= 0) return c0;
    if (t256 >= 256) return c1;
    int r0 = c0 & 31, g0 = (c0 >> 5) & 31, b0 = (c0 >> 10) & 31;
    int r1 = c1 & 31, g1 = (c1 >> 5) & 31, b1 = (c1 >> 10) & 31;
    int r = r0 + (((r1 - r0) * t256) >> 8);
    int g = g0 + (((g1 - g0) * t256) >> 8);
    int b = b0 + (((b1 - b0) * t256) >> 8);
    return (u16)(r | (g << 5) | (b << 10));
}

/* Keypad */
#define REG_KEYINPUT (*(vu16 *)(MEM_IO + 0x0130))
#define KEY_A      0x0001
#define KEY_B      0x0002
#define KEY_SELECT 0x0004
#define KEY_START  0x0008
#define KEY_RIGHT  0x0010
#define KEY_LEFT   0x0020
#define KEY_UP     0x0040
#define KEY_DOWN   0x0080
#define KEY_R      0x0100
#define KEY_L      0x0200

/* DMA registers */
#define REG_DMA1SAD (*(vu32 *)(MEM_IO + 0x00BC))
#define REG_DMA1DAD (*(vu32 *)(MEM_IO + 0x00C0))
#define REG_DMA1CNT (*(vu32 *)(MEM_IO + 0x00C4))

#define REG_DMA2SAD (*(vu32 *)(MEM_IO + 0x00C8))
#define REG_DMA2DAD (*(vu32 *)(MEM_IO + 0x00CC))
#define REG_DMA2CNT (*(vu32 *)(MEM_IO + 0x00D0))

#define REG_DMA3SAD (*(vu32 *)(MEM_IO + 0x00D4))
#define REG_DMA3DAD (*(vu32 *)(MEM_IO + 0x00D8))
#define REG_DMA3CNT (*(vu32 *)(MEM_IO + 0x00DC))

#define DMA_DST_INC     (0u << 21)
#define DMA_DST_FIXED   (2u << 21)
#define DMA_SRC_INC     (0u << 23)
#define DMA_SRC_FIXED   (2u << 23)
#define DMA_REPEAT      (1u << 25)
#define DMA_32          (1u << 26)
#define DMA_AT_FIFO     (3u << 28)
#define DMA_ENABLE      (1u << 31)

static inline void dma3_fill32(void *dst, u32 val, u32 word_count) {
    static volatile u32 fill_val;
    fill_val = val;
    REG_DMA3CNT = 0;
    __asm__ volatile("nop; nop" ::: "memory");
    REG_DMA3SAD = (u32)&fill_val;
    REG_DMA3DAD = (u32)dst;
    REG_DMA3CNT = word_count | DMA_SRC_FIXED | DMA_DST_INC | DMA_32 | DMA_ENABLE;
    __asm__ volatile("nop; nop" ::: "memory");
}

static inline void dma3_copy32(void *dst, const void *src, u32 word_count) {
    REG_DMA3CNT = 0;
    __asm__ volatile("nop; nop" ::: "memory");
    REG_DMA3SAD = (u32)src;
    REG_DMA3DAD = (u32)dst;
    REG_DMA3CNT = word_count | DMA_SRC_INC | DMA_DST_INC | DMA_32 | DMA_ENABLE;
    __asm__ volatile("nop; nop" ::: "memory");
}

/* Timers */
#define REG_TM0CNT_L (*(vu16 *)(MEM_IO + 0x0100))
#define REG_TM0CNT_H (*(vu16 *)(MEM_IO + 0x0102))
#define REG_TM1CNT_L (*(vu16 *)(MEM_IO + 0x0104))
#define REG_TM1CNT_H (*(vu16 *)(MEM_IO + 0x0106))
#define TM_ENABLE    0x0080

/* Sound / DirectSound */
#define REG_SOUNDCNT_L (*(vu16 *)(MEM_IO + 0x0080))
#define REG_SOUNDCNT_H (*(vu16 *)(MEM_IO + 0x0082))
#define REG_SOUNDCNT_X (*(vu16 *)(MEM_IO + 0x0084))
#define REG_FIFO_A     (MEM_IO + 0x00A0)
#define REG_FIFO_B     (MEM_IO + 0x00A4)

/* Interrupts */
#define REG_IE  (*(vu16 *)(MEM_IO + 0x0200))
#define REG_IF  (*(vu16 *)(MEM_IO + 0x0202))
#define REG_IME (*(vu16 *)(MEM_IO + 0x0208))
#define IRQ_VBLANK 0x0001

/* Waitstate */
#define REG_WAITCNT (*(vu16 *)(MEM_IO + 0x0204))

/* SRAM (8-bit bus only!) */
#define SRAM_PTR ((vu8 *)MEM_SRAM)

/* VBlank sync (BIOS SWI 0x05 VBlankIntrWait) */
extern volatile u32 g_irq_vblank_count;
extern void (*volatile g_irq_callback)(void);

static inline void vblank_intr_wait(void) {
    __asm__ volatile("swi 0x05" ::: "r0", "r1", "r2", "r3", "memory");
}

static inline void wait_vblank_poll(void) {
    while (REG_VCOUNT >= 160) {}
    while (REG_VCOUNT < 160) {}
}

#endif
