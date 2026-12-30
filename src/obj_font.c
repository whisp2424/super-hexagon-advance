#include "obj_font.h"
#include "font_data.h"
#include "font_fixes.h"
#include "raster.h"

/*
 * OBJ VRAM in Mode 4 starts at tile 512 (0x06014000), 16 KB total (512 4bpp tiles):
 * - Large 16x16 font: 64 glyphs * 4 tiles = 256 tiles -> tiles 576..831 (8 KB)
 * - Small 8x8 font:   64 glyphs * 1 tile  = 64 tiles  -> tiles 832..895 (2 KB)
 * Total used: 320 tiles = 10 KB / 16 KB!
 */
#define TILE_SMALL_BASE 832
#define TILE_LARGE_BASE 576

IWRAM_BSS static ObjAttr s_shadow_oam[128];
static int s_oam_used = 0;
static u8 s_small_adv[FONT_GLYPH_COUNT];
static u8 s_large_adv[FONT_GLYPH_COUNT];

static void write_small_1bpp_to_vram(int glyph_idx, const u8 rows[8]) {
    u32 *dst = VRAM_OBJ_TILES + ((TILE_SMALL_BASE - 512 + glyph_idx) * 8);
    for (int r = 0; r < 8; r++) {
        u8 bits = rows[r];
        u32 word = 0;
        for (int c = 0; c < 8; c++) {
            u32 px = (bits & (0x80u >> c)) ? 1u : 0u;
            word |= px << (c * 4);
        }
        dst[r] = word;
    }
}

static void write_large_1bpp_to_vram(int glyph_idx, const u16 rows[16]) {
    /* 16x16 OBJ 1D mapping = 4 tiles in TL, TR, BL, BR order */
    u32 *base = VRAM_OBJ_TILES + ((TILE_LARGE_BASE - 512 + glyph_idx * 4) * 8);
    for (int ty = 0; ty < 2; ty++) {
        for (int tx = 0; tx < 2; tx++) {
            u32 *dst = base + (ty * 2 + tx) * 8;
            for (int r = 0; r < 8; r++) {
                u16 bits = rows[ty * 8 + r];
                u32 word = 0;
                for (int c = 0; c < 8; c++) {
                    u32 px = (bits & (0x8000u >> (tx * 8 + c))) ? 1u : 0u;
                    word |= px << (c * 4);
                }
                dst[r] = word;
            }
        }
    }
}

void obj_text_init(void) {
    for (int i = 0; i < FONT_GLYPH_COUNT; i++) {
        s_small_adv[i] = font_small_advance[i];
        s_large_adv[i] = font_large_advance[i];
    }

    /* Copy small 8x8 font tiles (64 * 32 bytes = 2048 bytes = 512 words) */
    for (int i = 0; i < (FONT_GLYPH_COUNT * FONT_SMALL_TILE_BYTES) / 4; i++) {
        VRAM_OBJ_TILES[((TILE_SMALL_BASE - 512) * 8) + i] = ((const u32 *)font_small_4bpp)[i];
    }

    /* Copy large 16x16 font tiles (64 * 128 bytes = 8192 bytes = 2048 words) */
    for (int i = 0; i < (FONT_GLYPH_COUNT * FONT_LARGE_TILE_BYTES) / 4; i++) {
        VRAM_OBJ_TILES[((TILE_LARGE_BASE - 512) * 8) + i] = ((const u32 *)font_large_4bpp)[i];
    }

    /* Apply crisp overrides for glyphs that collapse in bumpitup.ttf at 8x8/16x16 */
    for (unsigned i = 0; i < sizeof(g_small_overrides) / sizeof(g_small_overrides[0]); i++) {
        int idx = font_char_index(g_small_overrides[i].ch);
        write_small_1bpp_to_vram(idx, g_small_overrides[i].rows);
        s_small_adv[idx] = g_small_overrides[i].advance;
    }
    for (unsigned i = 0; i < sizeof(g_large_overrides) / sizeof(g_large_overrides[0]); i++) {
        int idx = font_char_index(g_large_overrides[i].ch);
        write_large_1bpp_to_vram(idx, g_large_overrides[i].rows);
        s_large_adv[idx] = g_large_overrides[i].advance;
    }

    /* Initialize default text palette banks (color 0 = transparent, 1 = fg, 2 = shadow) */
    for (int b = 0; b < 6; b++) {
        PAL_OBJ_MEM[b * 16 + 0] = 0;
        PAL_OBJ_MEM[b * 16 + 1] = rgb15(255, 255, 255);
        PAL_OBJ_MEM[b * 16 + 2] = rgb15(0, 0, 0);
    }

    /* Hide all sprites */
    for (int i = 0; i < 128; i++) {
        s_shadow_oam[i].attr0 = ATTR0_HIDE;
        s_shadow_oam[i].attr1 = 0;
        s_shadow_oam[i].attr2 = 0;
        s_shadow_oam[i].fill = 0;
    }
    dma3_copy32(OAM_MEM, s_shadow_oam, sizeof(s_shadow_oam) / 4);
}

void obj_text_set_palbank(int bank, u16 fg, u16 shadow) {
    if (bank < 0 || bank > 15) return;
    PAL_OBJ_MEM[bank * 16 + 1] = fg;
    PAL_OBJ_MEM[bank * 16 + 2] = shadow;
}

void obj_text_begin(void) {
    s_oam_used = 0;
}

void obj_text_end(void) {
    for (int i = s_oam_used; i < 128; i++) {
        s_shadow_oam[i].attr0 = ATTR0_HIDE;
    }
    dma3_copy32(OAM_MEM, s_shadow_oam, sizeof(s_shadow_oam) / 4);
}

static int measure_small(const char *str) {
    int w = 0;
    for (const char *p = str; *p; p++) {
        int idx = font_char_index(*p);
        int adv = s_small_adv[idx];
        w += (adv > 0 && adv <= 8) ? adv : 6;
    }
    return w;
}

static int measure_large(const char *str) {
    int w = 0;
    for (const char *p = str; *p; p++) {
        int idx = font_char_index(*p);
        int adv = s_large_adv[idx];
        w += (adv > 0 && adv <= 16) ? adv : 12;
    }
    return w;
}

void obj_text_small(int x, int y, const char *str, int palbank) {
    int cx = x;
    for (const char *p = str; *p && s_oam_used < 128; p++) {
        int idx = font_char_index(*p);
        int adv = s_small_adv[idx];
        if (adv <= 0 || adv > 8) adv = 6;
        if (*p != ' ' && cx > -8 && cx < SCREEN_W && y > -8 && y < SCREEN_H) {
            ObjAttr *o = &s_shadow_oam[s_oam_used++];
            o->attr0 = ATTR0_Y(y) | ATTR0_4BPP | ATTR0_SQUARE;
            o->attr1 = ATTR1_X(cx) | ATTR1_SIZE_8;
            o->attr2 = ATTR2_ID(TILE_SMALL_BASE + idx) | ATTR2_PRIO(0) | ATTR2_PALBANK(palbank);
        }
        cx += adv;
    }
}

void obj_text_small_center(int cx, int y, const char *str, int palbank) {
    int w = measure_small(str);
    obj_text_small(cx - (w >> 1), y, str, palbank);
}

void obj_text_small_right(int rx, int y, const char *str, int palbank) {
    int w = measure_small(str);
    obj_text_small(rx - w, y, str, palbank);
}

void obj_text_big(int x, int y, const char *str, int palbank) {
    int cx = x;
    for (const char *p = str; *p && s_oam_used < 128; p++) {
        int idx = font_char_index(*p);
        int adv = s_large_adv[idx];
        if (adv <= 0 || adv > 16) adv = 12;
        if (*p != ' ' && cx > -16 && cx < SCREEN_W && y > -16 && y < SCREEN_H) {
            ObjAttr *o = &s_shadow_oam[s_oam_used++];
            o->attr0 = ATTR0_Y(y) | ATTR0_4BPP | ATTR0_SQUARE;
            o->attr1 = ATTR1_X(cx) | ATTR1_SIZE_16;
            o->attr2 = ATTR2_ID(TILE_LARGE_BASE + idx * 4) | ATTR2_PRIO(0) | ATTR2_PALBANK(palbank);
        }
        cx += adv;
    }
}

void obj_text_big_center(int cx, int y, const char *str, int palbank) {
    int w = measure_large(str);
    obj_text_big(cx - (w >> 1), y, str, palbank);
}

/* Software Mode 4 bitmap text helpers (for fallback or skewed panels) */
int fb_text_small_width(const char *str, int scale) {
    return measure_small(str) * scale;
}

int fb_text_big_width(const char *str) {
    return measure_large(str);
}

void fb_text_small(int x, int y, const char *str, u8 fg_col, int scale) {
    if (scale < 1) scale = 1;
    int cx = x;
    for (const char *p = str; *p; p++) {
        int idx = font_char_index(*p);
        int adv = s_small_adv[idx];
        if (adv <= 0 || adv > 8) adv = 6;
        if (*p != ' ') {
            const u8 *rows = font_small_1bpp[idx];
            /* Check override table so Mode 4 text matches OBJ text identically */
            for (unsigned oi = 0; oi < sizeof(g_small_overrides) / sizeof(g_small_overrides[0]); oi++) {
                if (g_small_overrides[oi].ch == *p) {
                    rows = g_small_overrides[oi].rows;
                    break;
                }
            }
            if (scale == 1) {
                fb_draw_glyph_8x8(cx, y, rows, fg_col);
            } else {
                for (int r = 0; r < FONT_SMALL_H; r++) {
                    u8 row = rows[r];
                    if (!row) continue;
                    for (int c = 0; c < FONT_SMALL_W; c++) {
                        if (row & (0x80 >> c)) {
                            fb_fill_rect(cx + c * scale, y + r * scale,
                                         cx + (c + 1) * scale - 1, y + (r + 1) * scale - 1, fg_col);
                        }
                    }
                }
            }
        }
        cx += adv * scale;
    }
}

void fb_text_small_center(int cx, int y, const char *str, u8 fg_col, int scale) {
    fb_text_small(cx - (fb_text_small_width(str, scale) >> 1), y, str, fg_col, scale);
}

void fb_text_big(int x, int y, const char *str, u8 fg_col) {
    int cx = x;
    for (const char *p = str; *p; p++) {
        int idx = font_char_index(*p);
        int adv = s_large_adv[idx];
        if (adv <= 0 || adv > 16) adv = 12;
        if (*p != ' ') {
            const u16 *rows = font_large_1bpp[idx];
            for (unsigned oi = 0; oi < sizeof(g_large_overrides) / sizeof(g_large_overrides[0]); oi++) {
                if (g_large_overrides[oi].ch == *p) {
                    rows = g_large_overrides[oi].rows;
                    break;
                }
            }
            for (int r = 0; r < FONT_LARGE_H; r++) {
                u16 row = rows[r];
                if (!row) continue;
                for (int c = 0; c < FONT_LARGE_W; c++) {
                    if (row & (0x8000 >> c)) {
                        fb_hline(cx + c, cx + c, y + r, fg_col);
                    }
                }
            }
        }
        cx += adv;
    }
}

void fb_text_big_center(int cx, int y, const char *str, u8 fg_col) {
    fb_text_big(cx - (measure_large(str) >> 1), y, str, fg_col);
}
