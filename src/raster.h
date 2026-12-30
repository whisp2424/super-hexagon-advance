#ifndef RASTER_H
#define RASTER_H

#include "gba.h"

/* Palette slot assignments for Mode 4 (256-color BG palette) */
#define COL_BLACK       0
#define COL_BG_DARK     1   /* slot 0: primary background wedge A */
#define COL_BG_LIGHT    2   /* slot 1: alternating background wedge B */
#define COL_BG_ALT      3   /* slot 8: 5-sided odd wedge color */
#define COL_CENTER_BG   4   /* center polygon interior */
#define COL_WALL        5   /* slot 2: walls even + center border */
#define COL_WALL_ODD    6   /* slot 3: walls odd */
#define COL_WALL_HI     7   /* slot 6: player-lane highlighted wall even */
#define COL_WALL_HI_ODD 8   /* slot 7: player-lane highlighted wall odd */
#define COL_PLAYER      9   /* slot 5: player triangle fill */
#define COL_PLAYER_ALT  10  /* slot 4: player alt fill / accent */
#define COL_ACCENT      11  /* bright highlight / HUD accent */
#define COL_WHITE       12  /* pure white (flash / text box) */
#define COL_DIM         13  /* darkened overlay / menu dim */
#define COL_HUD_BG      14  /* menu skew box dark fill */
#define COL_HUD_BORDER  15  /* menu box border */

/* Fast framebuffer pointer (current back buffer) */
extern u8 *g_fb;

/* Double buffer management */
void video_init(void);
void video_flip(void);
void video_set_bg_color(int idx, u16 bgr555);
void video_set_obj_color(int idx, u16 bgr555);

/* Clear current back buffer with color index using DMA3 */
void fb_clear(u8 color);

/* 2D integer point */
typedef struct {
    s16 x;
    s16 y;
} Pt2D;

/* Exact 3D perspective camera (matches gameclass::transformscene @ 0x420e40) */
typedef struct {
    int cx, cy;          /* screen center */
    s32 cos_ty, sin_ty;  /* Q12 cos/sin of tilt_y */
    s32 cos_rx, sin_rx;  /* Q12 cos/sin of xrot (sway + otis_angle) */
    s32 cam_z;           /* world units (850 - 5*tilt_y + zoom_z_offset + ...) */
    s32 fov_x, fov_y;    /* exact 1/3 scale of 768x480 (~236) */
} Cam3D;

/* Compact wall struct mirror for ARM IWRAM batch wall rasterizer */
typedef struct {
    s16 side;
    s32 dist;
    s32 width;
    u8  active;
} WallRef;

/* Fast IWRAM Mode 4 drawing primitives */
IWRAM_CODE void fb_hline(int x0, int x1, int y, u8 color);
IWRAM_CODE void fb_line(int x0, int y0, int x1, int y1, u8 color);
IWRAM_CODE void fb_thick_line(int x0, int y0, int x1, int y1, u8 color);
IWRAM_CODE void fb_fill_rect(int x0, int y0, int x1, int y1, u8 color);
IWRAM_CODE void fb_fill_convex_poly(const Pt2D *pts, int count, u8 color);
IWRAM_CODE void fb_fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, u8 color);
IWRAM_CODE void fb_fill_quad(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3, u8 color);
IWRAM_CODE void fb_fill_htrap(int y0, int y1, int lx0, int lx1, int rx0, int rx1, u8 color);
IWRAM_CODE void fb_fill_radial_wedges(int cx, int cy, int sides, const s32 *ray_dx, const s32 *ray_dy, const u8 *sector_cols);
IWRAM_CODE void fb_draw_bitmap_u32(int x, int y, int w, int h, int wpr, const u32 *bits, u8 col);
IWRAM_CODE void fb_draw_rle_spans(int ox, int oy, const u8 (*spans)[3], int count, u8 col);
IWRAM_CODE void fb_draw_glyph_8x8(int x, int y, const u8 rows[8], u8 col);
IWRAM_CODE void fb_draw_ring_circle(int cx, int cy, int r, int thickness, u8 col);

/* Fast IWRAM 3D projection & batch wall renderer (zero Thumb<->ARM per-wall overhead!) */
IWRAM_CODE Pt2D cam3d_project(const Cam3D *cam, s32 wx_q4, s32 wy_q4);
IWRAM_CODE void fb_render_walls_3d(const Cam3D *cam, const void *walls_ptr, int max_walls,
                                   int sides, const s32 *dir_x_q12, const s32 *dir_y_q12,
                                   const s32 *dir_xo_q12, const s32 *dir_yo_q12,
                                   s32 inner_r_q4, int player_side, bool ending_mode);
IWRAM_CODE void fb_draw_poly_ring(const Pt2D *poly_in, const Pt2D *poly_out, int sides,
                                  u8 col_fill, u8 col_border, bool fill_interior);

#endif
