#ifndef OBJ_FONT_H
#define OBJ_FONT_H

#include "gba.h"

/*
 * Hardware OBJ sprite text renderer.
 * Uses tiles 512..1023 (16 KB at 0x06014000) in Mode 4 so text floats
 * crisply over the rotating polygon framebuffer at zero CPU overdraw cost.
 */
void obj_text_init(void);
void obj_text_begin(void);
void obj_text_end(void);

/* Draw string using 8x8 glyphs (1 tile per char, compact crisp HUD) */
void obj_text_small(int x, int y, const char *str, int palbank);
void obj_text_small_center(int cx, int y, const char *str, int palbank);
void obj_text_small_right(int rx, int y, const char *str, int palbank);

/* Draw string using 16x16 glyphs (if available) */
void obj_text_big(int x, int y, const char *str, int palbank);
void obj_text_big_center(int cx, int y, const char *str, int palbank);

/* Palette helper for text palbanks (0=white, 1=black, 2=accent/wall, 3=yellow/gold, 4=gray) */
void obj_text_set_palbank(int bank, u16 fg, u16 shadow);

/* Mode 4 direct bitmap text fallback (useful for big skewed title banners or >128 chars) */
void fb_text_small(int x, int y, const char *str, u8 fg_col, int scale);
void fb_text_small_center(int cx, int y, const char *str, u8 fg_col, int scale);
void fb_text_big(int x, int y, const char *str, u8 fg_col);
void fb_text_big_center(int cx, int y, const char *str, u8 fg_col);
int  fb_text_small_width(const char *str, int scale);
int  fb_text_big_width(const char *str);

#endif
