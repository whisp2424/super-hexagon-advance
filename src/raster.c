#include "raster.h"
#include "math_lut.h"

u8 *g_fb = (u8 *)VRAM_PAGE1;
static int s_page = 0; /* 0 = displaying page0, drawing page1 */

void video_init(void) {
    s_page = 0;
    g_fb = (u8 *)VRAM_PAGE1;
    dma3_fill32(VRAM_PAGE0, 0, (SCREEN_W * SCREEN_H) / 4);
    dma3_fill32(VRAM_PAGE1, 0, (SCREEN_W * SCREEN_H) / 4);
    REG_DISPCNT = DCNT_MODE4 | DCNT_BG2 | DCNT_OBJ | DCNT_OBJ_1D;
}

void video_flip(void) {
    if (s_page == 0) {
        REG_DISPCNT = DCNT_MODE4 | DCNT_BG2 | DCNT_OBJ | DCNT_OBJ_1D | DCNT_PAGE;
        g_fb = (u8 *)VRAM_PAGE0;
        s_page = 1;
    } else {
        REG_DISPCNT = DCNT_MODE4 | DCNT_BG2 | DCNT_OBJ | DCNT_OBJ_1D;
        g_fb = (u8 *)VRAM_PAGE1;
        s_page = 0;
    }
}

void video_set_bg_color(int idx, u16 bgr555) {
    PAL_BG_MEM[idx & 0xFF] = bgr555;
}

void video_set_obj_color(int idx, u16 bgr555) {
    PAL_OBJ_MEM[idx & 0xFF] = bgr555;
}

extern void fill_words_arm(u32 *dst, u32 val, int words);
extern void fill_span_fast_asm(u16 *row, int x0, int x1, u32 c4);
extern void fill_span_noclip_asm(u16 *row, int x0, int x1, u32 c4);
extern void fill_trap_arm(u8 *row, int count, s32 lx_fp, s32 l_dx,
                          s32 rx_fp, s32 r_dx, u32 c4);
#define fill_span_fast fill_span_fast_asm

void fb_clear(u8 color) {
    u32 c = (u32)color;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);
    /* Interruptible ARM stmia clear (never blocks VBlank audio IRQ like DMA3!) */
    fill_words_arm((u32 *)g_fb, c4, (SCREEN_W * SCREEN_H) / 4);
}

IWRAM_CODE void fb_hline(int x0, int x1, int y, u8 color) {
    if ((unsigned)y >= SCREEN_H) return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    u32 c = (u32)color;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);
    fill_span_fast((u16 *)(g_fb + y * SCREEN_W), x0, x1, c4);
}

static inline void plot_px(int x, int y, u8 color) {
    if ((unsigned)x >= SCREEN_W || (unsigned)y >= SCREEN_H) return;
    u16 *p = (u16 *)(g_fb + y * SCREEN_W) + (x >> 1);
    u16 v = *p;
    if (x & 1) *p = (u16)((v & 0x00FF) | ((u16)color << 8));
    else       *p = (u16)((v & 0xFF00) | color);
}

IWRAM_CODE void fb_line(int x0, int y0, int x1, int y1, u8 color) {
    if ((x0 < 0 && x1 < 0) || (x0 >= SCREEN_W && x1 >= SCREEN_W) ||
        (y0 < 0 && y1 < 0) || (y0 >= SCREEN_H && y1 >= SCREEN_H)) return;

    int dx = iabs_val(x1 - x0);
    int dy = -iabs_val(y1 - y0);
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        plot_px(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err << 1;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

IWRAM_CODE void fb_thick_line(int x0, int y0, int x1, int y1, u8 color) {
    fb_line(x0, y0, x1, y1, color);
    fb_line(x0 + 1, y0, x1 + 1, y1, color);
    fb_line(x0, y0 + 1, x1, y1 + 1, color);
}

IWRAM_CODE void fb_fill_rect(int x0, int y0, int x1, int y1, u8 color) {
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    if (y0 < 0) y0 = 0;
    if (y1 >= SCREEN_H) y1 = SCREEN_H - 1;
    if (x1 < 0 || x0 >= SCREEN_W) return;
    u32 c = (u32)color;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);
    if (x0 <= 0 && x1 >= SCREEN_W - 1) {
        fill_words_arm((u32 *)(g_fb + y0 * SCREEN_W), c4, (y1 - y0 + 1) * (SCREEN_W / 4));
        return;
    }
    u8 *row = g_fb + y0 * SCREEN_W;
    for (int y = y0; y <= y1; y++) {
        fill_span_fast((u16 *)row, x0, x1, c4);
        row += SCREEN_W;
    }
}

/*
 * Fast ARM IWRAM convex polygon rasterizer (zero s64, zero division for dy <= 512!).
 * Uses inline fill_span_fast so adjacent triangles/quads never crack and stay locked at 60fps.
 */
IWRAM_BSS static s16 s_span_min[SCREEN_H];
IWRAM_BSS static s16 s_span_max[SCREEN_H];

static inline s32 fast_slope_fp(int dx, int dy) {
    if (dy <= 0) return 0;
    if (dy <= 512) {
        return dx * (s32)g_rcp_lut[dy];
    }
    int s = 0;
    while (dy > 512) {
        dy >>= 1;
        s++;
    }
    return (dx * (s32)g_rcp_lut[dy]) >> s;
}

static inline void raster_edge_fast(int x0, int y0, int x1, int y1) {
    if (y0 == y1) {
        if ((unsigned)y0 < SCREEN_H) {
            int lx = x0 < x1 ? x0 : x1;
            int rx = x0 > x1 ? x0 : x1;
            if (lx < s_span_min[y0]) s_span_min[y0] = (s16)lx;
            if (rx > s_span_max[y0]) s_span_max[y0] = (s16)rx;
        }
        return;
    }

    if (y0 > y1) {
        int t;
        t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
    }

    if (y1 < 0 || y0 >= SCREEN_H) return;

    int dy = y1 - y0;
    s32 dx_fp = fast_slope_fp(x1 - x0, dy);

    s32 x_fp = (x0 << 16) + 0x8000;
    int ys = y0;
    int ye = y1;

    if (ys < 0) {
        x_fp += dx_fp * (-ys);
        ys = 0;
    }
    if (ye >= SCREEN_H) {
        ye = SCREEN_H - 1;
    }

    for (int y = ys; y <= ye; y++) {
        int x = x_fp >> 16;
        if (x < s_span_min[y]) s_span_min[y] = (s16)x;
        if (x > s_span_max[y]) s_span_max[y] = (s16)x;
        x_fp += dx_fp;
    }
}

IWRAM_CODE void fb_fill_convex_poly(const Pt2D *pts, int count, u8 color) {
    if (count < 3) return;

    int py_min = pts[0].y, py_max = pts[0].y;
    int px_min = pts[0].x, px_max = pts[0].x;
    for (int i = 1; i < count; i++) {
        int x = pts[i].x, y = pts[i].y;
        if (y < py_min) py_min = y;
        if (y > py_max) py_max = y;
        if (x < px_min) px_min = x;
        if (x > px_max) px_max = x;
    }

    if (py_max < 0 || py_min >= SCREEN_H || px_max < 0 || px_min >= SCREEN_W) return;

    if (py_min < 0) py_min = 0;
    if (py_max >= SCREEN_H) py_max = SCREEN_H - 1;

    for (int y = py_min; y <= py_max; y++) {
        s_span_min[y] = 32000;
        s_span_max[y] = -32000;
    }

    int prev = count - 1;
    for (int i = 0; i < count; i++) {
        raster_edge_fast(pts[prev].x, pts[prev].y, pts[i].x, pts[i].y);
        prev = i;
    }

    u32 c = (u32)color;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);
    u8 *row = g_fb + py_min * SCREEN_W;
    for (int y = py_min; y <= py_max; y++) {
        int lx = s_span_min[y];
        int rx = s_span_max[y];
        if (lx <= rx) {
            fill_span_fast((u16 *)row, lx, rx, c4);
        }
        row += SCREEN_W;
    }
}

IWRAM_CODE void fb_fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, u8 color) {
    /* Sort vertices so y0 <= y1 <= y2 */
    int t;
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }

    if (y2 < 0 || y0 >= SCREEN_H || y0 == y2) return;

    u32 c = (u32)color;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);

    int total_h = y2 - y0;
    s32 dx_long = fast_slope_fp(x2 - x0, total_h);

    /* Upper half: y0 .. y1 */
    if (y1 > y0) {
        s32 dx_short = fast_slope_fp(x1 - x0, y1 - y0);
        s32 xl = (x0 << 16) + 0x8000;
        s32 xr = xl;
        s32 dxl = dx_long, dxr = dx_short;
        if (dx_short < dx_long) { dxl = dx_short; dxr = dx_long; }

        int ys = y0, ye = y1;
        if (ys < 0) {
            int skip = -ys;
            xl += dxl * skip;
            xr += dxr * skip;
            ys = 0;
        }
        if (ye >= SCREEN_H) ye = SCREEN_H - 1;
        if (ye >= ys) {
            fill_trap_arm(g_fb + ys * SCREEN_W, ye - ys + 1, xl, dxl, xr, dxr, c4);
        }
    }

    /* Lower half: y1 .. y2 */
    if (y2 > y1) {
        s32 dx_short = fast_slope_fp(x2 - x1, y2 - y1);
        s32 x_long_at_y1 = (x0 << 16) + 0x8000 + dx_long * (y1 - y0);
        s32 x_short_at_y1 = (x1 << 16) + 0x8000;
        s32 xl, xr, dxl, dxr;
        if (x_short_at_y1 < x_long_at_y1) {
            xl = x_short_at_y1; dxl = dx_short;
            xr = x_long_at_y1;  dxr = dx_long;
        } else {
            xl = x_long_at_y1;  dxl = dx_long;
            xr = x_short_at_y1; dxr = dx_short;
        }

        int ys = y1, ye = y2;
        if (ys < 0) {
            int skip = -ys;
            xl += dxl * skip;
            xr += dxr * skip;
            ys = 0;
        }
        if (ye >= SCREEN_H) ye = SCREEN_H - 1;
        if (ye >= ys) {
            fill_trap_arm(g_fb + ys * SCREEN_W, ye - ys + 1, xl, dxl, xr, dxr, c4);
        }
    }
}

/*
 * Single-pass zero-overdraw radial wedge filler in ARM IWRAM!
 * Replaces BOTH fb_clear() AND 3 giant offscreen triangle fills.
 * Every pixel of the 240x160 Mode 4 framebuffer is written EXACTLY ONCE.
 */
typedef struct {
    s32 x_fp;
    s32 slope_fp;
    u32 c4_left;
    u32 c4_right;
} WedgeRay;

static inline u32 pack_c4(u8 col) {
    u32 c = (u32)col;
    return c | (c << 8) | (c << 16) | (c << 24);
}

IWRAM_CODE void fb_fill_radial_wedges(int cx, int cy, int sides,
                                      const s32 *ray_dx, const s32 *ray_dy,
                                      const u8 *sector_cols) {
    /* Fast DMA3 clear shortcut when all background sectors share the exact same color (PAL 30!) */
    u16 ref_rgb = PAL_BG_MEM[sector_cols[0]];
    bool uniform = true;
    for (int i = 1; i < sides; i++) {
        if (PAL_BG_MEM[sector_cols[i]] != ref_rgb) { uniform = false; break; }
    }
    if (uniform) {
        fb_clear(sector_cols[0]);
        return;
    }

    WedgeRay up[8], dn[8];
    int n_up = 0, n_dn = 0;

    /* Classify rays into upper (dy < 0) and lower (dy > 0) halves */
    for (int i = 0; i < sides; i++) {
        s32 dx = ray_dx[i];
        s32 dy = ray_dy[i];
        u32 c_prev = pack_c4(sector_cols[(i == 0) ? (sides - 1) : (i - 1)]);
        u32 c_cur  = pack_c4(sector_cols[i]);

        if (dy < 0) {
            int ady = -dy, sh = 0;
            while (ady > 512) { ady >>= 1; sh++; }
            s32 s_fp = -((dx * (s32)g_rcp_lut[ady]) >> sh);
            WedgeRay r;
            r.slope_fp = s_fp;
            r.x_fp = (cx << 16) - cy * s_fp;
            r.c4_left = c_prev;
            r.c4_right = c_cur;
            int j = n_up++;
            while (j > 0 && up[j - 1].slope_fp < r.slope_fp) {
                up[j] = up[j - 1];
                j--;
            }
            up[j] = r;
        } else if (dy > 0) {
            int ady = dy, sh = 0;
            while (ady > 512) { ady >>= 1; sh++; }
            s32 s_fp = (dx * (s32)g_rcp_lut[ady]) >> sh;
            WedgeRay r;
            r.slope_fp = s_fp;
            r.x_fp = cx << 16;
            r.c4_left = c_cur;
            r.c4_right = c_prev;
            int j = n_dn++;
            while (j > 0 && dn[j - 1].slope_fp > r.slope_fp) {
                dn[j] = dn[j - 1];
                j--;
            }
            dn[j] = r;
        }
    }

    u32 c4_fallback = pack_c4(sector_cols[0]);
    int y_split = iclamp(cy, 0, SCREEN_H);

    /* Upper half: y = 0 .. y_split - 1 (already bounds-clipped -> noclip span entry!) */
    u8 *row = g_fb;
    for (int y = 0; y < y_split; y++) {
        int cur_x = 0;
        u32 col4 = (n_up > 0) ? up[0].c4_left : c4_fallback;
        for (int k = 0; k < n_up; k++) {
            int rx = up[k].x_fp >> 16;
            up[k].x_fp += up[k].slope_fp;
            if (rx > cur_x) {
                int ex = rx < SCREEN_W ? rx - 1 : SCREEN_W - 1;
                if (ex >= cur_x) {
                    fill_span_noclip_asm((u16 *)row, cur_x, ex, col4);
                }
                cur_x = rx;
                if (cur_x >= SCREEN_W) {
                    for (int m = k + 1; m < n_up; m++) up[m].x_fp += up[m].slope_fp;
                    break;
                }
            }
            col4 = up[k].c4_right;
        }
        if (cur_x < SCREEN_W) {
            fill_span_noclip_asm((u16 *)row, cur_x, SCREEN_W - 1, col4);
        }
        row += SCREEN_W;
    }

    /* Lower half: y = y_split .. SCREEN_H - 1 */
    if (y_split > cy) {
        int skip = y_split - cy;
        for (int k = 0; k < n_dn; k++) dn[k].x_fp += dn[k].slope_fp * skip;
    }
    row = g_fb + y_split * SCREEN_W;
    for (int y = y_split; y < SCREEN_H; y++) {
        int cur_x = 0;
        u32 col4 = (n_dn > 0) ? dn[0].c4_left : c4_fallback;
        for (int k = 0; k < n_dn; k++) {
            int rx = dn[k].x_fp >> 16;
            dn[k].x_fp += dn[k].slope_fp;
            if (rx > cur_x) {
                int ex = rx < SCREEN_W ? rx - 1 : SCREEN_W - 1;
                if (ex >= cur_x) {
                    fill_span_noclip_asm((u16 *)row, cur_x, ex, col4);
                }
                cur_x = rx;
                if (cur_x >= SCREEN_W) {
                    for (int m = k + 1; m < n_dn; m++) dn[m].x_fp += dn[m].slope_fp;
                    break;
                }
            }
            col4 = dn[k].c4_right;
        }
        if (cur_x < SCREEN_W) {
            fill_span_noclip_asm((u16 *)row, cur_x, SCREEN_W - 1, col4);
        }
        row += SCREEN_W;
    }
}

/* Fast axis-aligned horizontal trapezoid filler for HUD boxes & corner tabs */
IWRAM_CODE void fb_fill_htrap(int y0, int y1, int lx0, int lx1, int rx0, int rx1, u8 color) {
    if (y0 > y1 || y1 < 0 || y0 >= SCREEN_H) return;
    int dy = y1 - y0;
    s32 l_dx = (dy > 0) ? fast_slope_fp(lx1 - lx0, dy) : 0;
    s32 r_dx = (dy > 0) ? fast_slope_fp(rx1 - rx0, dy) : 0;
    s32 lx_fp = (lx0 << 16) + 0x8000;
    s32 rx_fp = (rx0 << 16) + 0x8000;
    if (y0 < 0) {
        lx_fp += l_dx * (-y0);
        rx_fp += r_dx * (-y0);
        y0 = 0;
    }
    if (y1 >= SCREEN_H) y1 = SCREEN_H - 1;
    fill_trap_arm(g_fb + y0 * SCREEN_W, y1 - y0 + 1, lx_fp, l_dx, rx_fp, r_dx, pack_c4(color));
}

/*
 * Ultra-fast O(1)-clipped segment-based convex quad filler in ARM IWRAM!
 * - Zero span-array clear
 * - O(1) vertical skip past offscreen top scanlines (fixes outer-wall slowdowns!)
 * - Segment-based inner loop with ZERO per-scanline edge switching
 * - Half-pixel rounding (+0x8000) for crisp symmetric small shapes
 */
static inline void fill_quad_inline(int x0, int y0, int x1, int y1,
                                    int x2, int y2, int x3, int y3, u8 color) {
    /* Quick bounding box reject */
    int py_min = y0, py_max = y0;
    if (y1 < py_min) py_min = y1; else if (y1 > py_max) py_max = y1;
    if (y2 < py_min) py_min = y2; else if (y2 > py_max) py_max = y2;
    if (y3 < py_min) py_min = y3; else if (y3 > py_max) py_max = y3;
    if (py_max < 0 || py_min >= SCREEN_H) return;

    int px_min = x0, px_max = x0;
    if (x1 < px_min) px_min = x1; else if (x1 > px_max) px_max = x1;
    if (x2 < px_min) px_min = x2; else if (x2 > px_max) px_max = x2;
    if (x3 < px_min) px_min = x3; else if (x3 > px_max) px_max = x3;
    if (px_max < 0 || px_min >= SCREEN_W) return;

    u32 c = (u32)color;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);

    if (py_min == py_max) {
        fill_span_fast((u16 *)(g_fb + py_min * SCREEN_W), px_min, px_max, c4);
        return;
    }

    int qx[4] = { x0, x1, x2, x3 };
    int qy[4] = { y0, y1, y2, y3 };

    int top = 0;
    if (qy[1] < qy[top]) top = 1;
    if (qy[2] < qy[top]) top = 2;
    if (qy[3] < qy[top]) top = 3;

    int li = top, ri = top;
    int l_next = (li + 3) & 3;
    int r_next = (ri + 1) & 3;
    int l_end_y = qy[l_next], r_end_y = qy[r_next];

    s32 lx_fp = (qx[li] << 16) + 0x8000;
    s32 rx_fp = (qx[ri] << 16) + 0x8000;
    s32 l_dx = fast_slope_fp(qx[l_next] - qx[li], l_end_y - qy[li]);
    s32 r_dx = fast_slope_fp(qx[r_next] - qx[ri], r_end_y - qy[ri]);

    int y = py_min;
    int ye = py_max < SCREEN_H ? py_max : (SCREEN_H - 1);

    for (int seg_guard = 0; seg_guard < 8 && y <= ye; seg_guard++) {
        int g = 0;
        while (y >= l_end_y && y < py_max && ++g <= 4) {
            li = l_next; l_next = (li + 3) & 3;
            l_end_y = qy[l_next];
            lx_fp = (qx[li] << 16) + 0x8000;
            l_dx = fast_slope_fp(qx[l_next] - qx[li], l_end_y - qy[li]);
        }
        g = 0;
        while (y >= r_end_y && y < py_max && ++g <= 4) {
            ri = r_next; r_next = (ri + 1) & 3;
            r_end_y = qy[r_next];
            rx_fp = (qx[ri] << 16) + 0x8000;
            r_dx = fast_slope_fp(qx[r_next] - qx[ri], r_end_y - qy[ri]);
        }

        int seg_end = (l_end_y < r_end_y) ? l_end_y : r_end_y;
        if (seg_end > ye) seg_end = ye;
        if (seg_end < y) seg_end = y;

        /* O(1) skip for segments completely above the top of the screen! */
        if (seg_end < 0) {
            int skip = seg_end - y;
            if (skip > 0) {
                lx_fp += l_dx * skip;
                rx_fp += r_dx * skip;
                y = seg_end;
            } else {
                lx_fp += l_dx;
                rx_fp += r_dx;
                y++;
            }
            continue;
        }

        /* O(1) clip when segment starts above y = 0 */
        if (y < 0) {
            int skip = -y;
            lx_fp += l_dx * skip;
            rx_fp += r_dx * skip;
            y = 0;
        }

        int draw_end = (seg_end == ye) ? ye : (seg_end - 1);
        if (draw_end >= y) {
            int count = draw_end - y + 1;
            fill_trap_arm(g_fb + y * SCREEN_W, count, lx_fp, l_dx, rx_fp, r_dx, c4);
            lx_fp += l_dx * count;
            rx_fp += r_dx * count;
            y = draw_end + 1;
        }
        if (seg_end == ye) break;
    }
}

IWRAM_CODE void fb_fill_quad(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3, u8 color) {
    fill_quad_inline(x0, y0, x1, y1, x2, y2, x3, y3, color);
}

/* Exact 3D perspective projection matching gameclass::transformscene @ 0x420e40 */
static inline Pt2D cam3d_project_inline(const Cam3D *cam, s32 wx_q4, s32 wy_q4) {
    s32 x1 = wx_q4;
    s32 y1 = (wy_q4 * cam->cos_ty) >> FX_SHIFT;
    s32 z1 = -((wy_q4 * cam->sin_ty) >> FX_SHIFT);

    s32 x2 = (x1 * cam->cos_rx + z1 * cam->sin_rx) >> FX_SHIFT;
    s32 z2 = (z1 * cam->cos_rx - x1 * cam->sin_rx) >> FX_SHIFT;

    s32 z = cam->cam_z + (z2 >> 4);
    if (z < 120) z = 120;

    int zs = z, sh = 0;
    while (zs > 512) { zs >>= 1; sh++; }
    s32 rcp = (s32)g_rcp_lut[zs];

    s32 nx = (x2 * cam->fov_x) >> 4;
    s32 ny = (y1 * cam->fov_y) >> 4;
    int shift = 16 + sh;
    s32 half = 1 << (shift - 1);

    Pt2D p = {
        (s16)(cam->cx + ((nx * rcp + half) >> shift)),
        (s16)(cam->cy + ((ny * rcp + half) >> shift))
    };
    return p;
}

IWRAM_CODE Pt2D cam3d_project(const Cam3D *cam, s32 wx_q4, s32 wy_q4) {
    return cam3d_project_inline(cam, wx_q4, wy_q4);
}

/*
 * Pure ARM IWRAM batch wall renderer:
 * Projects and fills all active walls in ONE Thumb->ARM call with zero division!
 * Wall layout MUST match Wall in game.h (side, dist, width, active).
 */
typedef struct {
    s16 side;
    s32 dist;
    s32 width;
    u8  active;
} WallPod;

IWRAM_CODE void fb_render_walls_3d(const Cam3D *cam, const void *walls_ptr, int max_walls,
                                   int sides, const s32 *dir_x_q12, const s32 *dir_y_q12,
                                   const s32 *dir_xo_q12, const s32 *dir_yo_q12,
                                   s32 inner_r_q4, int player_side, bool ending_mode) {
    const WallPod *walls = (const WallPod *)walls_ptr;

    /* Precompute 3D-rotated ray basis vectors ONCE per side (eliminates 60% of projection math!) */
    s32 rx_a[8], ry_a[8], rz_a[8];
    s32 rx_b[8], ry_b[8], rz_b[8];
    const s32 cos_ty = cam->cos_ty, sin_ty = cam->sin_ty;
    const s32 cos_rx = cam->cos_rx, sin_rx = cam->sin_rx;
    const s32 cam_z = cam->cam_z;
    const s32 fov_x = cam->fov_x, fov_y = cam->fov_y;
    const int cx = cam->cx, cy = cam->cy;

    for (int i = 0; i < sides; i++) {
        s32 dx = dir_x_q12[i], dy = dir_y_q12[i];
        s32 y1 = (dy * cos_ty) >> FX_SHIFT;
        s32 z1 = -((dy * sin_ty) >> FX_SHIFT);
        rx_a[i] = ((dx * cos_rx + z1 * sin_rx) >> FX_SHIFT) * fov_x;
        ry_a[i] = y1 * fov_y;
        rz_a[i] = (z1 * cos_rx - dx * sin_rx) >> FX_SHIFT;

        s32 dxo = dir_xo_q12[i], dyo = dir_yo_q12[i];
        s32 y1o = (dyo * cos_ty) >> FX_SHIFT;
        s32 z1o = -((dyo * sin_ty) >> FX_SHIFT);
        rx_b[i] = ((dxo * cos_rx + z1o * sin_rx) >> FX_SHIFT) * fov_x;
        ry_b[i] = y1o * fov_y;
        rz_b[i] = (z1o * cos_rx - dxo * sin_rx) >> FX_SHIFT;
    }

    #define PROJ_RAY(OUT_PT, R_Q4, RXF, RYF, RZ) do { \
        s32 _z = cam_z + (((R_Q4) * (RZ)) >> 16); \
        if (_z < 120) _z = 120; \
        int _zs = _z, _sh = 0; \
        while (_zs > 512) { _zs >>= 1; _sh++; } \
        s32 _rcp = (s32)g_rcp_lut[_zs]; \
        int _shift = 16 + _sh; \
        s32 _half = 1 << (_shift - 1); \
        s32 _nx = ((R_Q4) * ((RXF) >> 4)) >> 12; \
        s32 _ny = ((R_Q4) * ((RYF) >> 4)) >> 12; \
        (OUT_PT).x = (s16)(cx + ((_nx * _rcp + _half) >> _shift)); \
        (OUT_PT).y = (s16)(cy + ((_ny * _rcp + _half) >> _shift)); \
    } while (0)

    /* Tight dynamic max outer radius matched to current cam_z (exact screen-corner bound!) */
    s32 max_r_q4 = (sin_ty == 0) ? (cam_z * 10) : (cam_z * 11);

    /* Exact binary radial mapping: world_r = center_r + beat_pulse + (raw_dist / 5) */
    for (int i = 0; i < max_walls; i++) {
        const WallPod *w = &walls[i];
        if (!w->active || w->side >= sides) continue;

        s32 raw0, raw1;
        if (ending_mode) {
            if (w->dist > 3500) continue;
            s32 out_dist = 3500 - w->dist;
            raw1 = out_dist;
            raw0 = (out_dist > w->width) ? (out_dist - w->width) : 0;
            if (raw1 <= raw0) continue;
        } else {
            raw0 = w->dist;
            if (raw0 < 0) raw0 = 0;
            raw1 = raw0 + w->width;
            if (raw1 <= raw0) continue;
        }

        s32 r0_q4 = inner_r_q4 + ((raw0 * 3277) >> 10);
        if (r0_q4 > max_r_q4) continue;
        s32 r1_q4 = inner_r_q4 + ((raw1 * 3277) >> 10);
        if (r1_q4 > max_r_q4 + (48 << 4)) r1_q4 = max_r_q4 + (48 << 4);

        int s0 = w->side;
        int s1 = (s0 + 1 < sides) ? (s0 + 1) : 0;

        Pt2D p0, p1, p2, p3;
        PROJ_RAY(p0, r0_q4, rx_a[s0], ry_a[s0], rz_a[s0]);
        PROJ_RAY(p1, r0_q4, rx_b[s1], ry_b[s1], rz_b[s1]);

        /* Fast inner-edge radial cull: skips offscreen walls before projecting p2/p3! */
        if ((p0.x < 0 && p1.x < 0) || (p0.x >= SCREEN_W && p1.x >= SCREEN_W) ||
            (p0.y < 0 && p1.y < 0) || (p0.y >= SCREEN_H && p1.y >= SCREEN_H)) {
            continue;
        }

        PROJ_RAY(p2, r1_q4, rx_b[s1], ry_b[s1], rz_b[s1]);
        PROJ_RAY(p3, r1_q4, rx_a[s0], ry_a[s0], rz_a[s0]);

        u8 wcol;
        if (ending_mode) {
            wcol = (i & 1) ? COL_WALL_ODD : COL_WALL;
        } else if (s0 == player_side) {
            wcol = (i & 1) ? COL_WALL_HI_ODD : COL_WALL_HI;
        } else {
            wcol = (i & 1) ? COL_WALL_ODD : COL_WALL;
        }

        fill_quad_inline(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, wcol);
    }
    #undef PROJ_RAY
}

IWRAM_CODE void fb_draw_poly_ring(const Pt2D *poly_in, const Pt2D *poly_out, int sides,
                                  u8 col_fill, u8 col_border, bool fill_interior) {
    if (fill_interior) {
        /* 2 concentric convex fills instead of 1 + 6 quads: 3x faster & zero seam cracks! */
        fb_fill_convex_poly(poly_out, sides, col_border);
        fb_fill_convex_poly(poly_in, sides, col_fill);
        return;
    }
    for (int i = 0; i < sides; i++) {
        int j = (i + 1 < sides) ? (i + 1) : 0;
        fill_quad_inline(poly_in[i].x, poly_in[i].y, poly_in[j].x, poly_in[j].y,
                         poly_out[j].x, poly_out[j].y, poly_out[i].x, poly_out[i].y, col_border);
    }
}

IWRAM_CODE void fb_draw_bitmap_u32(int x, int y, int w, int h, int wpr, const u32 *bits, u8 col) {
    u32 c = (u32)col;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);
    for (int r = 0; r < h; r++) {
        int py = y + r;
        if ((unsigned)py >= SCREEN_H) continue;
        u16 *row = (u16 *)(g_fb + py * SCREEN_W);
        const u32 *rw = bits + r * wpr;
        int run_start = -1;
        for (int col_i = 0; col_i < w; col_i++) {
            u32 word = rw[col_i >> 5];
            int on = (int)((word >> (31 - (col_i & 31))) & 1u);
            if (on && run_start < 0) {
                run_start = col_i;
            } else if (!on && run_start >= 0) {
                fill_span_fast(row, x + run_start, x + col_i - 1, c4);
                run_start = -1;
            }
        }
        if (run_start >= 0) {
            fill_span_fast(row, x + run_start, x + w - 1, c4);
        }
    }
}

IWRAM_CODE void fb_draw_rle_spans(int ox, int oy, const u8 (*spans)[3], int count, u8 col) {
    u32 c = (u32)col;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);
    for (int i = 0; i < count; i++) {
        int py = oy + (int)spans[i][0];
        if ((unsigned)py >= SCREEN_H) continue;
        fill_span_fast((u16 *)(g_fb + py * SCREEN_W),
                       ox + (int)spans[i][1], ox + (int)spans[i][2], c4);
    }
}

IWRAM_CODE void fb_draw_glyph_8x8(int x, int y, const u8 rows[8], u8 col) {
    if (x <= -8 || x >= SCREEN_W || y <= -8 || y >= SCREEN_H) return;
    u16 hi = (u16)((u16)col << 8);
    u16 lo = (u16)col;
    for (int r = 0; r < 8; r++) {
        u8 bits = rows[r];
        if (!bits) continue;
        int py = y + r;
        if ((unsigned)py >= SCREEN_H) continue;
        u16 *row = (u16 *)(g_fb + py * SCREEN_W);
        for (int c_i = 0; c_i < 8; c_i++) {
            if (bits & (0x80u >> c_i)) {
                int px = x + c_i;
                if ((unsigned)px < SCREEN_W) {
                    u16 *p = row + (px >> 1);
                    if (px & 1) *p = (u16)((*p & 0x00FF) | hi);
                    else        *p = (u16)((*p & 0xFF00) | lo);
                }
            }
        }
    }
}

IWRAM_CODE void fb_draw_ring_circle(int cx, int cy, int r, int thickness, u8 col) {
    if (r <= 1) return;
    int r_in = r - thickness;
    if (r_in < 0) r_in = 0;
    int r2_out = r * r;
    int r2_in = r_in * r_in;
    u32 c = (u32)col;
    u32 c4 = c | (c << 8) | (c << 16) | (c << 24);

    int y0 = cy - r; if (y0 < 0) y0 = 0;
    int y1 = cy + r; if (y1 >= SCREEN_H) y1 = SCREEN_H - 1;
    int x_out = r;
    int x_in = r_in;

    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int dy2 = dy * dy;
        while (x_out > 0 && x_out * x_out + dy2 > r2_out) x_out--;
        while (x_out < r && (x_out + 1) * (x_out + 1) + dy2 <= r2_out) x_out++;
        u16 *row = (u16 *)(g_fb + y * SCREEN_W);
        if (dy2 >= r2_in) {
            fill_span_fast(row, cx - x_out, cx + x_out, c4);
        } else {
            while (x_in > 0 && x_in * x_in + dy2 > r2_in) x_in--;
            while (x_in < r_in && (x_in + 1) * (x_in + 1) + dy2 <= r2_in) x_in++;
            fill_span_fast(row, cx - x_out, cx - x_in, c4);
            fill_span_fast(row, cx + x_in, cx + x_out, c4);
        }
    }
}
