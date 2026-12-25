// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#include "rd2d.h"

#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
// A line of code that falls out of the L2 cache comes back from the flash, which takes longer than one from PSRAM.
#define RD_HOT IRAM_ATTR __attribute__((noinline))
// Small blocks would go to the internal RAM first, and there are thousands of sprites.
static void* rd_alloc(size_t n) {
    return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
}
#else
#define RD_HOT
static void* rd_alloc(size_t n) {
    return malloc(n);
}
#endif

// Sprites up to this height go without the table of line starts: 4 bytes a
// line are a third of a small figure, and skipping its lines costs little.
#define ROWS_FROM 64

rd_target   rd_screen;
rd_counters rd_last_frame;

static rd_counters count;

int  rd_lines = RD_ALL;
bool rd_can_open;

static int (*open_lines)(int line);
static uint16_t clear_color;

void rd_open(int (*paint)(int line)) {
    open_lines = paint;
    rd_lines   = 0;
}

void rd_need_slow(int line) {
    const int height = rd_screen.height;
    if (open_lines) {
        rd_lines = open_lines(line < height ? line : height);
    }
    if (!open_lines || rd_lines >= height) {
        open_lines = NULL;
        rd_lines   = RD_ALL;
    }
}

void rd_finish(void) {
    rd_need(RD_ALL);
    rd_can_open = true;
}

void rd_set_picture(uint16_t* px, int stride, int width, int height) {
    rd_need(RD_ALL);
    rd_screen = (rd_target){.px = px, .stride = stride, .width = width, .height = height};
    if (px) {
        rd_screen.cx1 = width;
        rd_screen.cy1 = height;
    }
    rd_last_frame = count;
    count         = (rd_counters){0};
}

static inline int max_i(int a, int b) {
    return a > b ? a : b;
}
static inline int min_i(int a, int b) {
    return a < b ? a : b;
}

// d + (s - d) * a / 32, all three channels in one multiplication.
static inline uint16_t mix565(uint32_t d, uint32_t s, unsigned a) {
    const uint32_t mask = 0x07E0F81F;
    d                   = (d | d << 16) & mask;
    s                   = (s | s << 16) & mask;
    d                   = ((s * a + d * (32 - a)) >> 5) & mask;
    return (uint16_t)(d | d >> 16);
}
static inline unsigned alpha32(unsigned a) {
    return (a * 32 + 127) / 255;
}

// ---------------------------------------------------------------- runs

enum { T_INDEX, T_PLAYER, T_SHADOW };

static const uint8_t* skip_line(const uint8_t* p) {
    for (;;) {
        const unsigned skip = p[0], n = p[1];
        p += 2;
        if (!n && !skip) {
            return p;
        }
        if (n >> 6 != T_SHADOW) {
            p += n & 63;
        }
    }
}

static const uint8_t* line_start(const rd_sprite* s, int row) {
    if (s->rows) {
        return s->ops + s->rows[row];
    }
    const uint8_t* p = s->ops;
    while (row-- > 0) {
        p = skip_line(p);
    }
    return p;
}

// Clips to the target. After it, x and y are picture coordinates and
// [*left, *right) are the visible columns of the sprite.
static bool clip_sprite(const rd_target* t, const rd_sprite* s, int* x, int* y, int* row0, int* row1, int* left,
                        int* right) {
    *x += t->ox;
    *y += t->oy;
    *row0  = max_i(max_i(*row0, 0), t->cy0 - *y);
    *row1  = min_i(min_i(*row1, s->h), t->cy1 - *y);
    *left  = max_i(0, t->cx0 - *x);
    *right = min_i(s->w, t->cx1 - *x);
    if (*row0 >= *row1 || *left >= *right) {
        ++count.culled;
        return false;
    }
    rd_need(*y + *row1);
    ++count.sprites;
    return true;
}

// Two shadow pixels at a time: no channel borrows from the next.
static inline uint16_t* shadow_run(uint16_t* d, unsigned n) {
    if (n && ((uintptr_t)d & 2)) {
        *d = rd_shadow565(*d);
        ++d;
        --n;
    }
    for (; n >= 2; n -= 2, d += 2) {
        uint32_t v;
        memcpy(&v, __builtin_assume_aligned(d, 4), 4);
        v -= (v >> 2) & 0x39E739E7;
        memcpy(__builtin_assume_aligned(d, 4), &v, 4);
    }
    if (n) {
        *d = rd_shadow565(*d);
        ++d;
    }
    return d;
}

RD_HOT void rd_sprite_draw(const rd_target* t, const rd_sprite* s, int x, int y, int row0, int row1, const uint16_t pal[256],
                    const uint16_t shade[4]) {
    int left, right;
    if (!clip_sprite(t, s, &x, &y, &row0, &row1, &left, &right)) {
        return;
    }
    const uint8_t* p      = line_start(s, row0);
    uint16_t*      line   = t->px + (ptrdiff_t)(y + row0) * t->stride + x;
    const bool     whole  = left == 0 && right == s->w;
    unsigned       pixels = 0;
    for (int row = row0; row < row1; ++row, line += t->stride) {
        if (whole) {
            uint16_t* d = line;
            for (;;) {
                const unsigned skip = p[0], op = p[1];
                p += 2;
                d += skip;
                if (op == 0) {
                    if (skip == 0) {
                        break;
                    }
                    continue;
                }
                const unsigned  n = op & 63;
                uint16_t* const e = d + n;
                pixels += n;
                if (op < 64) {
                    if (pal) {
                        while (e - d >= 4) {
                            const unsigned a = p[0], b = p[1], c = p[2], f = p[3];
                            d[0] = pal[a];
                            d[1] = pal[b];
                            d[2] = pal[c];
                            d[3] = pal[f];
                            d += 4;
                            p += 4;
                        }
                        while (d < e) {
                            *d++ = pal[*p++];
                        }
                    } else {
                        p += n;
                    }
                } else if (op >= T_SHADOW << 6) {
                    shadow_run(d, n);
                } else if (shade) {
                    while (d < e) {
                        *d++ = shade[*p++];
                    }
                } else {
                    p += n;
                }
                d = e;
            }
        } else {
            int at = 0;
            for (;;) {
                const unsigned skip = p[0], op = p[1];
                p += 2;
                at += (int)skip;
                if (op == 0) {
                    if (skip == 0) {
                        break;
                    }
                    continue;
                }
                const int n = (int)(op & 63), a = max_i(at, left), b = min_i(at + n, right);
                if (b > a) {
                    pixels += (unsigned)(b - a);
                }
                if (op >= T_SHADOW << 6) {
                    if (b > a) {
                        shadow_run(line + a, (unsigned)(b - a));
                    }
                } else {
                    const uint16_t* table = op < 64 ? pal : shade;
                    if (table) {
                        for (int i = a; i < b; ++i) {
                            line[i] = table[p[i - at]];
                        }
                    }
                    p += n;
                }
                at += n;
            }
        }
    }
    count.pixels += pixels;
}

RD_HOT void rd_sprite_solid(const rd_target* t, const rd_sprite* s, int x, int y, int row0, int row1, uint32_t color) {
    int left, right;
    if (color >> 24 == 0 || !clip_sprite(t, s, &x, &y, &row0, &row1, &left, &right)) {
        return;
    }
    const unsigned a32  = alpha32(color >> 24);
    const uint16_t c    = rd_rgb565(color >> 16 & 255, color >> 8 & 255, color & 255);
    const uint8_t* p    = line_start(s, row0);
    uint16_t*      line = t->px + (ptrdiff_t)(y + row0) * t->stride + x;
    for (int row = row0; row < row1; ++row, line += t->stride) {
        int at = 0;
        for (;;) {
            const unsigned skip = p[0], op = p[1];
            p += 2;
            at += (int)skip;
            if (op == 0) {
                if (skip == 0) {
                    break;
                }
                continue;
            }
            const int n = (int)(op & 63), b = min_i(at + n, right);
            int       i = max_i(at, left);
            if (b > i) {
                count.pixels += (unsigned)(b - i);
            }
            if (color == 0x40000000) {
                if (b > i) {
                    shadow_run(line + i, (unsigned)(b - i));
                }
            } else {
                for (; i < b; ++i) {
                    line[i] = mix565(line[i], c, a32);
                }
            }
            if (op < T_SHADOW << 6) {
                p += n;
            }
            at += n;
        }
    }
}

void rd_sprite_alpha(const rd_target* t, const rd_sprite* s, int x, int y, int row0, int row1, const uint16_t pal[256],
                     const uint16_t shade[4], unsigned alpha) {
    int left, right;
    if (alpha == 0 || !clip_sprite(t, s, &x, &y, &row0, &row1, &left, &right)) {
        return;
    }
    const unsigned a32 = alpha32(alpha), shadow = alpha32(0x40 * alpha / 255);
    const uint8_t* p    = line_start(s, row0);
    uint16_t*      line = t->px + (ptrdiff_t)(y + row0) * t->stride + x;
    for (int row = row0; row < row1; ++row, line += t->stride) {
        int at = 0;
        for (;;) {
            const unsigned skip = p[0], op = p[1];
            p += 2;
            at += (int)skip;
            if (op == 0) {
                if (skip == 0) {
                    break;
                }
                continue;
            }
            const int n = (int)(op & 63), a = max_i(at, left), b = min_i(at + n, right);
            if (b > a) {
                count.pixels += (unsigned)(b - a);
            }
            if (op >= T_SHADOW << 6) {
                for (int i = a; i < b; ++i) {
                    line[i] = mix565(line[i], 0, shadow);
                }
            } else {
                const uint16_t* table = op < 64 ? pal : shade;
                if (table) {
                    for (int i = a; i < b; ++i) {
                        line[i] = mix565(line[i], table[p[i - at]], a32);
                    }
                }
                p += n;
            }
            at += n;
        }
    }
}

// ---------------------------------------------------------------- scaled and wrapped

// For the slow path: the source column of each visible target column, and one decoded line.
#define MAX_COLUMNS 1024
#define NOTHING     0xFFFF
static struct {
    uint16_t  column[MAX_COLUMNS];
    uint8_t   part[MAX_COLUMNS];  // the interpolation's weight of the next column, 0..255
    uint16_t* line;               // palette number, 0x100 + shade, 0x200 for shadow, or NOTHING
    int       line_width;
}* slow;

static bool slow_ready(int line_width) {
    if (!slow) {
        slow = calloc(1, sizeof *slow);
        if (!slow) {
            return false;
        }
    }
    if (slow->line_width < line_width) {
        free(slow->line);
        slow->line       = rd_alloc((size_t)line_width * 2);
        slow->line_width = slow->line ? line_width : 0;
    }
    return slow->line_width >= line_width;
}

static int period(int size) {
    int p = 1;
    while (p < size) {
        p <<= 1;
    }
    return p;
}

// Where the middle of target pixel i of n falls in m source pixels from `from`: the pixel, NOTHING outside.
// On the border of two pixels it is the first one, as OpenGL did it in our comparisons.
static unsigned source_of(int i, int n, int m, int from, int size, int wrap) {
    const int at = from + (n == m ? i : ((2 * i + 1) * m - 1) / (2 * n));
    const int r  = at >= 0 && at < size ? at : at & (wrap - 1);
    return r < size ? (unsigned)r : NOTHING;
}

typedef struct {
    int x0, y0, x1, y1;  // the visible part of dst, in picture coordinates
    int x, y;            // dst's corner there
} area;

static bool clip_area(const rd_target* t, rd_rect dst, area* a) {
    a->x  = dst.x + t->ox;
    a->y  = dst.y + t->oy;
    a->x0 = max_i(a->x, t->cx0);
    a->y0 = max_i(a->y, t->cy0);
    a->x1 = min_i(min_i(a->x + dst.w, t->cx1), a->x0 + MAX_COLUMNS);
    a->y1 = min_i(a->y + dst.h, t->cy1);
    return a->x0 < a->x1 && a->y0 < a->y1;
}

static void decode_line(const rd_sprite* s, int row, int sx, uint16_t* out, int width) {
    memset(out, 0xFF, (size_t)width * 2);
    const uint8_t* p  = line_start(s, row);
    int            at = sx;
    for (;;) {
        const unsigned skip = p[0], op = p[1];
        p += 2;
        at += (int)skip;
        if (op == 0) {
            if (skip == 0) {
                return;
            }
            continue;
        }
        const unsigned type = op >> 6;
        for (int i = 0; i < (int)(op & 63); ++i, ++at) {
            const unsigned v = type == T_SHADOW ? 0x200 : (type << 8 | *p++);
            if (at >= 0 && at < width) {
                out[at] = (uint16_t)v;
            }
        }
    }
}

void rd_sprite_scaled(const rd_target* t, const rd_sprite* s, int sx, int sy, int sw, int sh, rd_rect dst, rd_rect src,
                      const uint16_t pal[256], const uint16_t shade[4], unsigned alpha, uint32_t solid) {
    area a;
    if (!s->h || sw <= 0 || sh <= 0 || !clip_area(t, dst, &a) || !slow_ready(sw)) {
        return;
    }
    rd_need(a.y1);
    ++count.sprites;
    const unsigned a32 = alpha32(alpha), s32 = alpha32(solid ? solid >> 24 : 0x40 * alpha / 255);
    const uint16_t one = rd_rgb565(solid >> 16 & 255, solid >> 8 & 255, solid & 255);  // black without solid
    const int      wx = period(sw), wy = period(sh);
    for (int x = a.x0; x < a.x1; ++x) {
        slow->column[x - a.x0] = (uint16_t)source_of(x - a.x, dst.w, src.w, src.x, sw, wx);
    }
    int have = -1;
    for (int y = a.y0; y < a.y1; ++y) {
        const int v = (int)source_of(y - a.y, dst.h, src.h, src.y, sh, wy);
        if (v == NOTHING || v < sy || v >= sy + s->h) {
            continue;
        }
        if (v != have) {
            decode_line(s, v - sy, sx, slow->line, sw);
            have = v;
        }
        uint16_t* d = t->px + (ptrdiff_t)y * t->stride + a.x0;
        for (int i = 0; i < a.x1 - a.x0; ++i, ++d) {
            const unsigned u = slow->column[i];
            const unsigned c = u == NOTHING ? NOTHING : slow->line[u];
            if (c == NOTHING) {
                continue;
            }
            if (solid || c >= 0x200) {
                *d = mix565(*d, one, s32);
            } else {
                const uint16_t* table = c < 0x100 ? pal : shade;
                if (table) {
                    *d = a32 == 32 ? table[c & 0xFF] : mix565(*d, table[c & 0xFF], a32);
                }
            }
        }
    }
}

static inline uint32_t times(uint32_t v, unsigned c, int light) {
    v = (v * c + 127) / 255 * (uint32_t)light;
    return v > 255 ? 255 : v;
}

// One 0xAARRGGBB pixel, multiplied by the colour, onto the picture.
static inline void put32(uint16_t* d, uint32_t v, uint32_t color, int light) {
    unsigned a = v >> 24;
    if (a == 0) {
        return;
    }
    unsigned r = v >> 16 & 255, g = v >> 8 & 255, b = v & 255;
    if (color != 0xFFFFFFFF || light != 1) {
        r = times(r, color >> 16 & 255, light);
        g = times(g, color >> 8 & 255, light);
        b = times(b, color & 255, light);
        a = (a * (color >> 24) + 127) / 255;
    }
    const uint16_t c = rd_rgb565(r, g, b);
    *d               = a == 255 ? c : mix565(*d, c, alpha32(a));
}

static inline uint32_t mix32(uint32_t p, uint32_t q, unsigned w) {
    const uint32_t m  = 0x00FF00FF;
    const uint32_t lo = ((p & m) * (256 - w) + (q & m) * w) >> 8 & m;
    const uint32_t hi = ((p >> 8 & m) * (256 - w) + (q >> 8 & m) * w) & ~m;
    return hi | lo;
}

static void image_smooth(const rd_target* t, const rd_image* img, rd_rect dst, rd_rect src, const area* a,
                         uint32_t color, int light) {
    // Between the middles of the source pixels, in 1/256; the edge pixels repeat.
    for (int x = a->x0; x < a->x1; ++x) {
        int at = src.x * 256 + (int)(((int64_t)(2 * (x - a->x) + 1) * src.w * 256) / (2 * (int64_t)dst.w)) - 128;
        at     = min_i(max_i(at, 0), (img->w - 1) * 256);
        slow->column[x - a->x0] = (uint16_t)(at >> 8);
        slow->part[x - a->x0]   = (uint8_t)at;
    }
    for (int y = a->y0; y < a->y1; ++y) {
        int at = src.y * 256 + (int)(((int64_t)(2 * (y - a->y) + 1) * src.h * 256) / (2 * (int64_t)dst.h)) - 128;
        at     = min_i(max_i(at, 0), (img->h - 1) * 256);
        const uint32_t* p = (const uint32_t*)img->px + (ptrdiff_t)(at >> 8) * img->w;
        const uint32_t* q = (at >> 8) + 1 < img->h ? p + img->w : p;
        const unsigned  w = (unsigned)at & 255;
        uint16_t*       d = t->px + (ptrdiff_t)y * t->stride + a->x0;
        for (int i = 0; i < a->x1 - a->x0; ++i, ++d) {
            const unsigned u = slow->column[i], n = (int)u + 1 < img->w ? u + 1 : u, f = slow->part[i];
            put32(d, mix32(mix32(p[u], p[n], f), mix32(q[u], q[n], f), w), color, light);
        }
    }
}

// One line of palette numbers at full brightness. column: the source column
// of each pixel, NULL for one after the other. key: the clear number or -1.
RD_HOT static void line8(uint16_t* d, const uint8_t* p, const uint16_t* column, int n, const uint16_t* pal, int key) {
    if (column && key < 0) {
        for (; n >= 4; n -= 4, d += 4, column += 4) {
            const unsigned a = p[column[0]], b = p[column[1]], c = p[column[2]], e = p[column[3]];
            d[0] = pal[a];
            d[1] = pal[b];
            d[2] = pal[c];
            d[3] = pal[e];
        }
        while (n-- > 0) {
            *d++ = pal[p[*column++]];
        }
    } else if (column) {
        for (; n-- > 0; ++d) {
            const int c = p[*column++];
            if (c != key) {
                *d = pal[c];
            }
        }
    } else if (key < 0) {
        for (; n >= 4; n -= 4, d += 4, p += 4) {
            const unsigned a = p[0], b = p[1], c = p[2], e = p[3];
            d[0] = pal[a];
            d[1] = pal[b];
            d[2] = pal[c];
            d[3] = pal[e];
        }
        while (n-- > 0) {
            *d++ = pal[*p++];
        }
    } else {
        for (; n >= 4; n -= 4, d += 4, p += 4) {
            const int a = p[0], b = p[1], c = p[2], e = p[3];
            if (a != key) {
                d[0] = pal[a];
            }
            if (b != key) {
                d[1] = pal[b];
            }
            if (c != key) {
                d[2] = pal[c];
            }
            if (e != key) {
                d[3] = pal[e];
            }
        }
        for (; n-- > 0; ++d) {
            const int c = *p++;
            if (c != key) {
                *d = pal[c];
            }
        }
    }
}

// The usual case: no scaling, src inside the picture.
static void image_plain(const rd_target* t, const rd_image* img, const area* a, int sx, int sy, const uint16_t* pal,
                        uint32_t color, int light) {
    const int      n     = a->x1 - a->x0;
    const unsigned alpha = alpha32(color >> 24);
    for (int y = a->y0; y < a->y1; ++y) {
        uint16_t*       d  = t->px + (ptrdiff_t)y * t->stride + a->x0;
        const ptrdiff_t at = (ptrdiff_t)(y - a->y + sy) * img->w + (a->x0 - a->x + sx);
        if (img->bytes == 4) {
            const uint32_t* p = (const uint32_t*)img->px + at;
            for (int i = 0; i < n; ++i) {
                put32(d + i, p[i], color, light);
            }
            continue;
        }
        const uint8_t* p = (const uint8_t*)img->px + at;
        if (alpha == 32) {
            line8(d, p, NULL, n, pal, img->key);
        } else {
            for (int i = 0; i < n; ++i) {
                if (p[i] != img->key) {
                    d[i] = mix565(d[i], pal[p[i]], alpha);
                }
            }
        }
    }
}

static int clear_lines(int line);

// slow->column is filled for the area when the image is not drawn one to one.
static void image_area(const rd_target* t, const rd_image* img, const area* a, rd_rect dst, rd_rect src,
                       const uint16_t* pal, uint32_t color, int light, bool plain, bool gaps) {
    if (plain) {
        image_plain(t, img, a, src.x, src.y, pal, color, light);
        return;
    }
    const int      wy    = period(img->h), n = a->x1 - a->x0;
    const unsigned alpha = alpha32(color >> 24);
    for (int y = a->y0; y < a->y1; ++y) {
        const unsigned v = source_of(y - a->y, dst.h, src.h, src.y, img->h, wy);
        if (v == NOTHING) {
            continue;
        }
        uint16_t*    d  = t->px + (ptrdiff_t)y * t->stride + a->x0;
        const size_t at = (size_t)v * (size_t)img->w;
        if (img->bytes == 1 && alpha == 32 && !gaps) {
            line8(d, (const uint8_t*)img->px + at, slow->column, n, pal, img->key);
            continue;
        }
        for (int i = 0; i < n; ++i, ++d) {
            const unsigned u = slow->column[i];
            if (u == NOTHING) {
                continue;
            }
            if (img->bytes == 4) {
                put32(d, ((const uint32_t*)img->px)[at + u], color, light);
            } else {
                const int c = ((const uint8_t*)img->px)[at + u];
                if (c != img->key) {
                    *d = alpha == 32 ? pal[c] : mix565(*d, pal[c], alpha);
                }
            }
        }
    }
}

void rd_image_draw(const rd_target* t, const rd_image* img, rd_rect dst, rd_rect src, const uint16_t pal[256],
                   uint32_t color, int light) {
    area a;
    if (img->w <= 0 || img->h <= 0 || color >> 24 == 0 || !clip_area(t, dst, &a)) {
        return;
    }
    ++count.images;
    count.image_pixels += (uint32_t)((a.x1 - a.x0) * (a.y1 - a.y0));
    const bool inside = src.x >= 0 && src.y >= 0 && src.x + src.w <= img->w && src.y + src.h <= img->h;
    const bool plain  = inside && dst.w == src.w && dst.h == src.h;
    if (!plain && !slow_ready(0)) {
        return;
    }
    if (!plain && img->smooth && img->bytes == 4 && inside) {
        rd_need(a.y1);
        image_smooth(t, img, dst, src, &a, color, light);
        return;
    }
    bool gaps = false;
    if (!plain) {
        const int wx = period(img->w);
        for (int x = a.x0; x < a.x1; ++x) {
            const unsigned u       = source_of(x - a.x, dst.w, src.w, src.x, img->w, wx);
            slow->column[x - a.x0] = (uint16_t)u;
            gaps |= u == NOTHING;
        }
    }
    // Over lines that wait for their black: write the picture and the black
    // between its pixels in one go. The menus start every frame that way.
    if (open_lines == clear_lines && a.y0 <= rd_lines && a.y1 > rd_lines && a.x0 == 0 && a.x1 == rd_screen.width &&
        t->px == rd_screen.px && img->bytes == 1 && alpha32(color >> 24) == 32 && inside) {
        area painted = a, black = a;
        painted.y1 = black.y0 = rd_lines;
        image_area(t, img, &painted, dst, src, pal, color, light, plain, gaps);
        rd_image all = *img;
        uint16_t with_black[256];
        memcpy(with_black, pal, sizeof with_black);
        if (img->key >= 0) {
            with_black[img->key] = clear_color;
        }
        all.key = -1;
        image_area(t, &all, &black, dst, src, with_black, color, light, plain, gaps);
        rd_lines = a.y1;
        if (rd_lines >= rd_screen.height) {
            open_lines = NULL;
            rd_lines   = RD_ALL;
        }
        return;
    }
    rd_need(a.y1);
    image_area(t, img, &a, dst, src, pal, color, light, plain, gaps);
}

// ---------------------------------------------------------------- shapes

static void fill_line(uint16_t* d, uint16_t* e, uint16_t c) {
    if (d < e && ((uintptr_t)d & 2)) {
        *d++ = c;
    }
    const uint32_t two = (uint32_t)c << 16 | c;
    for (; e - d >= 8; d += 8) {
        uint32_t* w = __builtin_assume_aligned(d, 4);
        for (int i = 0; i < 4; ++i) {
            memcpy(w + i, &two, 4);
        }
    }
    while (d < e) {
        *d++ = c;
    }
}

// Some more lines than asked for: the next sprite is often a little lower.
static int clear_lines(int line) {
    line = min_i(line + 16, rd_screen.height);
    for (int y = rd_lines; y < line; ++y) {
        uint16_t* d = rd_screen.px + (ptrdiff_t)y * rd_screen.stride;
        fill_line(d, d + rd_screen.width, clear_color);
    }
    return line;
}

void rd_fill(const rd_target* t, int x0, int y0, int x1, int y1, uint32_t color) {
    x0 = max_i(x0 + t->ox, t->cx0);
    y0 = max_i(y0 + t->oy, t->cy0);
    x1 = min_i(x1 + t->ox, t->cx1);
    y1 = min_i(y1 + t->oy, t->cy1);
    if (x0 >= x1 || y0 >= y1 || color >> 24 == 0) {
        return;
    }
    const uint16_t c = rd_rgb565(color >> 16 & 255, color >> 8 & 255, color & 255);
    const unsigned a = alpha32(color >> 24);
    if (rd_can_open && color >> 24 == 255 && t->px == rd_screen.px && x0 == 0 && y0 == 0 && x1 == rd_screen.width &&
        y1 == rd_screen.height) {
        rd_need(RD_ALL);
        clear_color = c;
        rd_open(clear_lines);
        return;
    }
    rd_need(y1);
    for (int y = y0; y < y1; ++y) {
        uint16_t *d = t->px + (ptrdiff_t)y * t->stride + x0, *const e = d + (x1 - x0);
        if (color >> 24 == 255) {
            fill_line(d, e, c);
        } else if (color == 0x40000000) {
            shadow_run(d, (unsigned)(e - d));
        } else {
            for (; d < e; ++d) {
                *d = mix565(*d, c, a);
            }
        }
    }
}

void rd_line(const rd_target* t, int x0, int y0, int x1, int y1, int width, uint32_t color) {
    const int  dx = abs(x1 - x0), dy = abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    const bool flat = dx >= dy;  // a wide line grows across its direction
    const int  from = -(width / 2), to = from + width;
    int        err = dx - dy;
    for (int n = max_i(dx, dy); n >= 0; --n) {
        if (flat) {
            rd_fill(t, x0, y0 + from, x0 + 1, y0 + to, color);
        } else {
            rd_fill(t, x0 + from, y0, x0 + to, y0 + 1, color);
        }
        const int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void rd_border3d(const rd_target* t, int x0, int y0, int x1, int y1, bool elevated) {
    const uint32_t black = 0xFF000000;
    if (elevated) {
        rd_fill(t, x1 - 1, y0, x1, y1, black);
        rd_fill(t, x1 - 2, y0 + 1, x1 - 1, y1, black);
        rd_fill(t, x0, y1 - 1, x1 - 2, y1, black);
        rd_fill(t, x0 + 1, y1 - 2, x1 - 2, y1 - 1, black);
    } else {
        rd_fill(t, x0, y0, x0 + 1, y1, black);
        rd_fill(t, x0 + 1, y0, x0 + 2, y1 - 1, black);
        rd_fill(t, x0 + 2, y0, x1, y0 + 1, black);
        rd_fill(t, x0 + 2, y0 + 1, x1 - 1, y0 + 2, black);
    }
}

// ---------------------------------------------------------------- palettes

static rd_palette* palettes[RD_PALETTES];
static unsigned    palette_count;

unsigned rd_palette_add(const uint8_t* rgb) {
    static unsigned last;
    if (last < palette_count && memcmp(palettes[last]->rgb, rgb, 768) == 0) {
        return last;
    }
    for (unsigned i = 0; i < palette_count; ++i) {
        if (memcmp(palettes[i]->rgb, rgb, 768) == 0) {
            return last = i;
        }
    }
    rd_palette* p = palette_count < RD_PALETTES ? rd_alloc(sizeof *p) : NULL;
    if (!p) {
        return RD_PALETTES;
    }
    memcpy(p->rgb, rgb, 768);
    for (int i = 0; i < 256; ++i) {
        p->px[i] = rd_rgb565(p->rgb[i][0], p->rgb[i][1], p->rgb[i][2]);
    }
    palettes[palette_count] = p;
    return last = palette_count++;
}

const rd_palette* rd_palette_get(unsigned number) {
    static const rd_palette black;
    return number < palette_count ? palettes[number] : &black;
}

const uint16_t* rd_tint(unsigned palette, uint32_t color, int light) {
    enum { TABLES = 8 };
    static struct {
        uint32_t color;
        uint16_t palette;
        uint8_t  light, used;
        uint32_t when;
        uint16_t px[256];
    }* tables;
    static uint32_t now;
    color &= 0xFFFFFF;
    const rd_palette* p = rd_palette_get(palette);
    if (color == 0xFFFFFF && light == 1) {
        return p->px;
    }
    if (!tables) {
        tables = calloc(TABLES, sizeof *tables);
        if (!tables) {
            return p->px;
        }
    }
    int oldest = 0;
    for (int i = 0; i < TABLES; ++i) {
        if (tables[i].used && tables[i].color == color && tables[i].palette == palette && tables[i].light == light) {
            tables[i].when = ++now;
            return tables[i].px;
        }
        if (now - tables[i].when > now - tables[oldest].when) {
            oldest = i;
        }
    }
    tables[oldest].color   = color;
    tables[oldest].palette = (uint16_t)palette;
    tables[oldest].light   = (uint8_t)light;
    tables[oldest].used    = 1;
    tables[oldest].when    = ++now;
    for (int i = 0; i < 256; ++i) {
        tables[oldest].px[i] = rd_rgb565(times(p->rgb[i][0], color >> 16, light),
                                         times(p->rgb[i][1], color >> 8 & 255, light),
                                         times(p->rgb[i][2], color & 255, light));
    }
    return tables[oldest].px;
}

static struct {
    uint32_t color;  // with 0xFF on top; 0 for a free place
    uint16_t px[4];
} shades[16];
static uint8_t greys[4] = {255, 232, 184, 156};

void rd_set_greys(const uint8_t g[4]) {
    memcpy(greys, g, 4);
    memset(shades, 0, sizeof shades);
}

const uint16_t* rd_shades(uint32_t color) {
    static unsigned next;
    color |= 0xFF000000;
    for (int i = 0; i < 16; ++i) {
        if (shades[i].color == color) {
            return shades[i].px;
        }
    }
    const unsigned at = next++ & 15;
    shades[at].color  = color;
    for (int i = 0; i < 4; ++i) {
        shades[at].px[i] = rd_rgb565(times(greys[i], color >> 16 & 255, 1), times(greys[i], color >> 8 & 255, 1),
                                     times(greys[i], color & 255, 1));
    }
    return shades[at].px;
}

// ---------------------------------------------------------------- packing

static inline int type_of(const uint8_t* idx, const uint8_t* player, int i, int key, bool shadow) {
    if (player && player[i] != 0xFF) {
        return T_PLAYER;
    }
    if (idx[i] == key) {
        return -1;
    }
    return shadow ? T_SHADOW : T_INDEX;
}

// Returns the length of the line's runs; writes them when out is not NULL.
static size_t pack_line(const uint8_t* idx, const uint8_t* player, int w, int key, bool shadow, uint8_t* out) {
    size_t n = 0;
    int    x = 0, at = 0;  // at: up to where the runs have come
    while (x < w) {
        const int type = type_of(idx, player, x, key, shadow);
        if (type < 0) {
            ++x;
            continue;
        }
        while (x - at > 255) {
            if (out) {
                out[n]     = 255;
                out[n + 1] = 0;
            }
            n += 2;
            at += 255;
        }
        int e = x + 1;
        while (e < w && e - x < 63 && type_of(idx, player, e, key, shadow) == type) {
            ++e;
        }
        if (out) {
            out[n]     = (uint8_t)(x - at);
            out[n + 1] = (uint8_t)(type << 6 | (e - x));
            if (type != T_SHADOW) {
                memcpy(out + n + 2, (type == T_PLAYER ? player : idx) + x, (size_t)(e - x));
            }
        }
        n += 2 + (type != T_SHADOW ? (size_t)(e - x) : 0);
        at = x = e;
    }
    if (out) {
        out[n] = out[n + 1] = 0;
    }
    return n + 2;
}

rd_sprite* rd_sprite_pack(const uint8_t* idx, const uint8_t* player, int w, int h, int key, bool shadow) {
    int x0 = w, x1 = 0, y0 = h, y1 = 0;
    for (int y = 0; y < h; ++y) {
        const uint8_t *p = idx + (size_t)y * (size_t)w, *pl = player ? player + (size_t)y * (size_t)w : NULL;
        int            a = 0, b = w;
        while (a < w && type_of(p, pl, a, key, shadow) < 0) {
            ++a;
        }
        if (a == w) {
            continue;
        }
        while (type_of(p, pl, b - 1, key, shadow) < 0) {
            --b;
        }
        x0 = min_i(x0, a);
        x1 = max_i(x1, b);
        y0 = min_i(y0, y);
        y1 = y + 1;
    }
    if (x0 >= x1) {
        x0 = x1 = y0 = y1 = 0;
    }
    const int    sw = x1 - x0, sh = y1 - y0;
    const bool   table = sh >= ROWS_FROM;
    const size_t head  = sizeof(rd_sprite) + (table ? (size_t)sh * 4 : 0);
    size_t       bytes = head;
    for (int y = y0; y < y1; ++y) {
        const size_t o = (size_t)y * (size_t)w + (size_t)x0;
        bytes += pack_line(idx + o, player ? player + o : NULL, sw, key, shadow, NULL);
    }
    uint8_t* block = rd_alloc(bytes);
    if (!block) {
        return NULL;
    }
    rd_sprite* s    = (rd_sprite*)block;
    uint32_t*  rows = table ? (uint32_t*)(block + sizeof(rd_sprite)) : NULL;
    uint8_t*   ops  = block + head;
    size_t     n    = 0;
    for (int y = y0; y < y1; ++y) {
        const size_t o = (size_t)y * (size_t)w + (size_t)x0;
        if (rows) {
            rows[y - y0] = (uint32_t)n;
        }
        n += pack_line(idx + o, player ? player + o : NULL, sw, key, shadow, ops + n);
    }
    *s = (rd_sprite){(int16_t)x0, (int16_t)y0, (uint16_t)sw, (uint16_t)sh, rows, ops};
    return s;
}

void rd_sprite_free(rd_sprite* s) {
    free(s);
}

size_t rd_sprite_bytes(const rd_sprite* s) {
    const uint8_t* p = s->rows && s->h ? s->ops + s->rows[s->h - 1] : s->ops;
    for (int n = s->rows ? min_i(s->h, 1) : s->h; n > 0; --n) {
        p = skip_line(p);
    }
    return (size_t)(p - (const uint8_t*)s);
}

rd_sprite* rd_sprite_copy_to(const rd_sprite* s, void* dst) {
    rd_sprite* c = dst;
    memcpy(dst, s, rd_sprite_bytes(s));
    c->rows = s->rows ? (const uint32_t*)((const uint8_t*)dst + ((const uint8_t*)s->rows - (const uint8_t*)s)) : NULL;
    c->ops  = (const uint8_t*)dst + (s->ops - (const uint8_t*)s);
    return c;
}

rd_sprite* rd_sprite_copy(const rd_sprite* s) {
    void* dst = rd_alloc(rd_sprite_bytes(s));
    return dst ? rd_sprite_copy_to(s, dst) : NULL;
}

void rd_sprite_unpack(const rd_sprite* s, uint8_t* idx, uint8_t* player, int w, uint8_t shadow_index) {
    const uint8_t* p = s->ops;
    for (int row = 0; row < s->h; ++row) {
        size_t at = (size_t)(s->y + row) * (size_t)w + (size_t)s->x;
        for (;;) {
            const unsigned skip = p[0], op = p[1], n = op & 63;
            p += 2;
            at += skip;
            if (op == 0) {
                if (skip == 0) {
                    break;
                }
                continue;
            }
            if (op >= T_SHADOW << 6) {
                memset(idx + at, shadow_index, n);
            } else {
                if (op < 64) {
                    memcpy(idx + at, p, n);
                } else if (player) {
                    memcpy(player + at, p, n);
                }
                p += n;
            }
            at += n;
        }
    }
}
