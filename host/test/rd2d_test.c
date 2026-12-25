// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Draws random sprites and pictures with random clips, positions and scales
// and compares every pixel with a plain picture-by-pixel version of the same.
#include "rd2d.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 90, H = 70, STRIDE = W + 7, MAX = 330 };

static uint16_t got[STRIDE * H], want[STRIDE * H];
static uint8_t  idx[MAX * MAX], player[MAX * MAX];
static uint32_t seed = 1;
static int      failed;

static int rnd(int from, int to) {
    seed = seed * 1103515245u + 12345u;
    return from + (int)((seed >> 8) % (unsigned)(to - from + 1));
}

static uint16_t mix(uint16_t d, uint16_t s, unsigned alpha) {
    const unsigned a = (alpha * 32 + 127) / 255;
    const unsigned r = ((s >> 11) * a + (d >> 11) * (32 - a)) / 32;
    const unsigned g = ((s >> 5 & 63) * a + (d >> 5 & 63) * (32 - a)) / 32;
    const unsigned b = ((s & 31) * a + (d & 31) * (32 - a)) / 32;
    return (uint16_t)(r << 11 | g << 5 | b);
}

static uint16_t dark(uint16_t d) {
    const unsigned r = d >> 11, g = d >> 5 & 63, b = d & 31;
    return (uint16_t)((r - r / 4) << 11 | (g - g / 4) << 5 | (b - b / 4));
}

static void check(const char* what, int round) {
    if (memcmp(got, want, sizeof got) != 0) {
        int i = 0;
        while (got[i] == want[i]) {
            ++i;
        }
        if (failed < 10) {
            printf("%s: round %d: pixel %d,%d is %04x, not %04x\n", what, round, i % STRIDE, i / STRIDE, got[i],
                   want[i]);
        }
        ++failed;
    }
}

static void new_target(void) {
    for (int i = 0; i < STRIDE * H; ++i) {
        got[i] = want[i] = (uint16_t)rnd(0, 0xFFFF);
    }
    rd_set_picture(got, STRIDE, W, H);
    if (rnd(0, 3)) {
        rd_screen.cx0 = rnd(0, W);
        rd_screen.cx1 = rnd(rd_screen.cx0, W);
        rd_screen.cy0 = rnd(0, H);
        rd_screen.cy1 = rnd(rd_screen.cy0, H);
    }
    rd_screen.ox = rnd(-50, 50);
    rd_screen.oy = rnd(-50, 50);
}

static uint16_t* visible(int x, int y) {
    x += rd_screen.ox;
    y += rd_screen.oy;
    return x >= rd_screen.cx0 && x < rd_screen.cx1 && y >= rd_screen.cy0 && y < rd_screen.cy1 ? &want[y * STRIDE + x]
                                                                                              : NULL;
}

static int source(int i, int n, int m, int from, int size) {
    int wrap = 1;
    while (wrap < size) {
        wrap *= 2;
    }
    int at = from + ((2 * i + 1) * m - 1) / (2 * n);
    at     = ((at % wrap) + wrap) % wrap;
    return at < size ? at : -1;
}

static void random_bitmap(int w, int h, int key, bool with_player) {
    const int kind = rnd(0, 3);  // empty, full, runs, noise
    int       run = 0, v = key, p = 0xFF;
    for (int i = 0; i < w * h; ++i) {
        if (run-- <= 0) {
            run = kind == 3 ? 0 : rnd(0, 200);
            v   = kind == 0 || (kind != 1 && rnd(0, 1)) ? key : rnd(0, 255);
            p   = with_player && kind != 0 && rnd(0, 2) == 0 ? rnd(0, 3) : 0xFF;
        }
        idx[i]    = (uint8_t)(v == key ? key : rnd(0, 255));
        player[i] = (uint8_t)(p == 0xFF ? 0xFF : rnd(0, 3));
    }
}

static void sprites(int round, const uint16_t* pal, const uint16_t* shade) {
    const int  w = rnd(1, rnd(0, 9) ? 80 : MAX), h = rnd(1, rnd(0, 3) ? 60 : 130), key = rnd(0, 255);
    const bool with_player = rnd(0, 1), as_shadow = !with_player && rnd(0, 2) == 0;
    random_bitmap(w, h, key, with_player);
    rd_sprite* s = rd_sprite_pack(idx, with_player ? player : NULL, w, h, key, as_shadow);

    uint8_t *back = malloc((size_t)(w * h)), *pback = malloc((size_t)(w * h));
    memset(back, key, (size_t)(w * h));
    memset(pback, 0xFF, (size_t)(w * h));
    rd_sprite_unpack(s, back, pback, w, (uint8_t)(key + 1));
    for (int i = 0; i < w * h; ++i) {
        const bool    is_player = with_player && player[i] != 0xFF;
        const uint8_t v         = is_player || idx[i] == key ? (uint8_t)key : as_shadow ? (uint8_t)(key + 1) : idx[i];
        if (back[i] != v || pback[i] != (is_player ? player[i] : 0xFF)) {
            printf("unpack: round %d: pixel %d\n", round, i);
            ++failed;
            break;
        }
    }
    free(back);
    free(pback);

    rd_sprite* c = rd_sprite_copy(s);
    rd_sprite_free(s);
    s = c;

    new_target();
    const int      x = rnd(-120, W + 20), y = rnd(-120, H + 20), row0 = rnd(0, 1) ? 0 : rnd(-5, h);
    const int      row1 = rnd(0, 1) ? h : rnd(row0, h + 5), how = rnd(0, 3);
    const unsigned alpha = rnd(0, 1) ? 255u : (unsigned)rnd(0, 255);
    const uint32_t one = rnd(0, 1) ? 0x40000000 : alpha << 24 | (uint32_t)rnd(0, 0xFFFFFF);
    if (how == 3) {
        const rd_rect dst = {x, y, rnd(1, 100), rnd(1, 100)}, src = {rnd(-w, w), rnd(-h, h), rnd(1, 2 * w), rnd(1, 2 * h)};
        const uint32_t solid = rnd(0, 1) ? 0 : (uint32_t)rnd(1, 255) << 24 | (uint32_t)rnd(0, 0xFFFFFF);
        rd_sprite_scaled(&rd_screen, s, s->x, s->y, w, h, dst, src, pal, shade, alpha, solid);
        for (int j = 0; j < dst.h; ++j) {
            for (int i = 0; i < dst.w; ++i) {
                const int u = source(i, dst.w, src.w, src.x + 8 * 512, w), v = source(j, dst.h, src.h, src.y + 8 * 512, h);
                uint16_t* d = visible(x + i, y + j);
                if (!d || u < 0 || v < 0) {
                    continue;
                }
                const int  k = v * w + u;
                const bool is_player = with_player && player[k] != 0xFF;
                if (!is_player && idx[k] == key) {
                    continue;
                }
                *d = solid       ? mix(*d, rd_rgb565(solid >> 16 & 255, solid >> 8 & 255, solid & 255), solid >> 24)
                     : as_shadow ? mix(*d, 0, 0x40 * alpha / 255)
                                 : mix(*d, is_player ? shade[player[k]] : pal[idx[k]], alpha);
            }
        }
        // The library divides negative positions towards zero: only compare where the source starts inside
        if (src.x >= 0 && src.y >= 0) {
            check("scaled sprite", round);
        }
    } else {
        if (how == 0) {
            rd_sprite_draw(&rd_screen, s, x, y, row0, row1, pal, shade);
        } else if (how == 1) {
            rd_sprite_solid(&rd_screen, s, x, y, row0, row1, one);
        } else {
            rd_sprite_alpha(&rd_screen, s, x, y, row0, row1, pal, shade, alpha);
        }
        for (int j = 0; j < h; ++j) {
            for (int i = 0; i < w; ++i) {
                const int  k = j * w + i;
                const bool is_player = with_player && player[k] != 0xFF;
                uint16_t*  d = visible(x - s->x + i, y - s->y + j);
                if (!d || (!is_player && idx[k] == key) || j - s->y < row0 || j - s->y >= row1) {
                    continue;
                }
                const uint16_t v = is_player ? shade[player[k]] : pal[idx[k]];
                if (how == 0) {
                    *d = as_shadow ? dark(*d) : v;
                } else if (how == 1) {
                    *d = one == 0x40000000 ? dark(*d) : mix(*d, rd_rgb565(one >> 16 & 255, one >> 8 & 255, one & 255), one >> 24);
                } else {
                    *d = as_shadow ? mix(*d, 0, 0x40 * alpha / 255) : mix(*d, v, alpha);
                }
            }
        }
        check(how == 0 ? "sprite" : how == 1 ? "one colour" : "alpha", round);
    }
    rd_sprite_free(s);
}

static void images(int round, const uint16_t* pal) {
    static uint32_t rgba[MAX * MAX];
    const int       w = rnd(1, 80), h = rnd(1, 80);
    const bool      four = rnd(0, 1), plain = rnd(0, 1);
    random_bitmap(w, h, 7, false);
    for (int i = 0; i < w * h; ++i) {
        rgba[i] = (uint32_t)rnd(0, 0xFFFFFF) | (rnd(0, 1) ? 0xFF000000u : 0);
    }
    rd_image img = {four ? (const void*)rgba : idx, w, h, four ? 4 : 1, rnd(0, 1) ? 7 : -1, false};
    rd_rect  src = {rnd(0, w - 1), rnd(0, h - 1), rnd(1, 2 * w), rnd(1, 2 * h)};
    rd_rect  dst = {rnd(-120, W), rnd(-120, H), rnd(1, 120), rnd(1, 120)};
    if (plain) {
        src.w = dst.w = rnd(1, w - src.x);
        src.h = dst.h = rnd(1, h - src.y);
    }
    const uint32_t alpha = rnd(0, 1) ? 255u : (uint32_t)rnd(0, 255);
    new_target();
    rd_image_draw(&rd_screen, &img, dst, src, pal, alpha << 24 | 0xFFFFFF, 1);
    for (int j = 0; j < dst.h; ++j) {
        for (int i = 0; i < dst.w; ++i) {
            const int u = source(i, dst.w, src.w, src.x, w), v = source(j, dst.h, src.h, src.y, h);
            uint16_t* d = visible(dst.x + i, dst.y + j);
            if (!d || u < 0 || v < 0) {
                continue;
            }
            const uint32_t c = rgba[v * w + u];
            if (four ? c >> 24 != 0 : idx[v * w + u] != img.key) {
                *d = mix(*d, four ? rd_rgb565(c >> 16 & 255, c >> 8 & 255, c & 255) : pal[idx[v * w + u]], alpha);
            }
        }
    }
    check(plain ? "picture" : "scaled picture", round);

    // Interpolated: only that it stays inside, and that a picture of one colour keeps it
    for (int i = 0; i < w * h; ++i) {
        rgba[i] = 0xFF336699;
    }
    img = (rd_image){rgba, w, h, 4, -1, true};
    src = (rd_rect){0, 0, w, h};
    new_target();
    rd_image_draw(&rd_screen, &img, dst, src, NULL, 0xFFFFFFFF, 1);
    for (int j = 0; j < dst.h; ++j) {
        for (int i = 0; i < dst.w; ++i) {
            uint16_t* d = visible(dst.x + i, dst.y + j);
            if (d) {
                *d = rd_rgb565(0x33, 0x66, 0x99);
            }
        }
    }
    check("smooth picture", round);
}

static void shapes(int round) {
    new_target();
    const int      x0 = rnd(-99, 150), y0 = rnd(-99, 150), x1 = x0 + rnd(-3, 90), y1 = y0 + rnd(-3, 90);
    const uint32_t alpha = rnd(0, 1) ? 255u : (uint32_t)rnd(0, 255);
    const uint32_t color = alpha << 24 | (uint32_t)rnd(0, 0xFFFFFF);
    rd_fill(&rd_screen, x0, y0, x1, y1, color);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            uint16_t* d = visible(x, y);
            if (d) {
                *d = mix(*d, rd_rgb565(color >> 16 & 255, color >> 8 & 255, color & 255), alpha);
            }
        }
    }
    check("fill", round);
    // A line only has to stay inside the clip: the sanitizer and the lines around the picture see the rest
    rd_line(&rd_screen, rnd(-300, 300), rnd(-300, 300), rnd(-300, 300), rnd(-300, 300), rnd(1, 5), color);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < STRIDE; ++x) {
            const bool inside = x >= rd_screen.cx0 && x < rd_screen.cx1 && y >= rd_screen.cy0 && y < rd_screen.cy1;
            if (!inside && got[y * STRIDE + x] != want[y * STRIDE + x]) {
                printf("line: round %d: outside of the clip\n", round);
                ++failed;
                return;
            }
        }
    }
}

int main(void) {
    uint8_t rgb[768];
    for (int i = 0; i < 768; ++i) {
        rgb[i] = (uint8_t)rnd(0, 255);
    }
    const unsigned number = rd_palette_add(rgb);
    if (rd_palette_add(rgb) != number || rd_tint(number, 0xFFFFFFFF, 1) != rd_palette_get(number)->px) {
        printf("palette: not the same one\n");
        ++failed;
    }
    const uint16_t* pal = rd_palette_get(number)->px;
    uint16_t        shade[4];
    memcpy(shade, rd_shades(0xFF3080C0), sizeof shade);
    enum { ROUNDS = 40000 };
    for (int i = 0; i < ROUNDS; ++i) {
        sprites(i, pal, shade);
        images(i, pal);
        shapes(i);
    }
    printf("rd2d: %d rounds, %d differences\n", ROUNDS, failed);
    return failed != 0;
}
