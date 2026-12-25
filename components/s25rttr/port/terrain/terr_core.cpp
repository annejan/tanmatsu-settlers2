// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Compile with -O2 -fno-tree-scev-cprop -fno-ivopts: GCC 15 then needs 12.1
// instructions a pixel, not 13.1. The two passes make work before and after
// the loop of span(), and most rows are short.
#include "terr_core.h"
#include <string.h>

#ifdef TERR_STATS
#define STAT(x) x
#else
#define STAT(x)
#endif

namespace terr {
namespace {
struct P
{
    int32_t x, y;
};

inline int32_t slope(const int32_t* recip, int32_t dx, int32_t dy)
{
    return dy < RECIPS ? dx * recip[dy] : (dx * 65536) / dy;
}
inline int32_t wrap(int32_t v, int32_t n)
{
    v %= n;
    return v < 0 ? v + n : v;
}
inline int32_t floorDiv(int32_t a, int32_t b)
{
    return a >= 0 ? a / b : -((b - 1 - a) / b);
}

// Part of a row. V is the texel's row in its top VSH bits, L has the light's
// level in bits 25..30. One level for each 4 pixels.
__attribute__((noinline)) void span(uint16_t* d, int32_t n, const uint8_t* p, uint32_t V, int32_t dV, uint32_t L,
                                    int32_t dL, const uint16_t* light)
{
    const auto level = [&]() __attribute__((always_inline)) {
        const auto* row = reinterpret_cast<const uint16_t*>(reinterpret_cast<const char*>(light) + ((L >> 16) & 0x7E00));
        L += dL;
        return row;
    };
    if(dV == 0)
    {
        p += V >> (32 - VSH);
        for(; n >= 4; n -= 4, d += 4, p += 4 * ROWS)
        {
            const uint16_t* row = level();
            const uint32_t t0 = p[0], t1 = p[ROWS], t2 = p[2 * ROWS], t3 = p[3 * ROWS];
            d[0] = row[t0];
            d[1] = row[t1];
            d[2] = row[t2];
            d[3] = row[t3];
        }
        const uint16_t* row = level();
        for(; n > 0; --n, p += ROWS)
            *d++ = row[*p];
        return;
    }
    const auto texel = [&](int i) __attribute__((always_inline)) {
        const uint32_t t = p[(V >> (32 - VSH)) + (i << VSH)];
        V += dV;
        return t;
    };
    for(; n >= 4; n -= 4, d += 4, p += 4 * ROWS)
    {
        const uint16_t* row = level();
        d[0] = row[texel(0)];
        d[1] = row[texel(1)];
        d[2] = row[texel(2)];
        d[3] = row[texel(3)];
    }
    const uint16_t* row = level();
    for(; n > 0; --n, p += ROWS)
        *d++ = row[texel(0)];
}

// The triangle's picture: the terrain with the edges that its neighbours draw over it
const uint8_t* composite(Ctx& c, unsigned t, unsigned usd, unsigned e0, unsigned e1, unsigned e2)
{
    const uint8_t* base = c.base + (t * 2 + usd) * PIC;
    if(!(e0 | e1 | e2))
        return base;
    const uint32_t key = 0x80000000u | usd | t << 1 | e0 << 8 | e1 << 13 | e2 << 18;
    const unsigned set = ((key * 2654435761u) >> 16) % (SLOTS / 4) * 4;
    unsigned best = set;
    for(unsigned i = set; i < set + 4; ++i)
    {
        if(c.slots[i].key == key)
        {
            c.slots[i].used = ++c.tick;
            return c.comp + i * PIC;
        }
        if(c.slots[i].used < c.slots[best].used)
            best = i;
    }
    c.slots[best] = {key, ++c.tick};
    ++c.built;
    uint8_t* o = c.comp + best * PIC;
    memcpy(o, base, PIC);
    const unsigned e[3] = {e0, e1, e2};
    for(unsigned s = 0; s < 3; ++s)
    {
        if(!e[s])
            continue;
        const uint8_t* v = c.over + (((e[s] - 1) * 2 + usd) * 3 + s) * PIC;
        for(int i = 0; i < PIC; i += 4)
        {
            uint32_t any;
            memcpy(&any, __builtin_assume_aligned(v + i, 4), 4);
            if(!any)
                continue;
            for(int j = i; j < i + 4; ++j)
                if(v[j])
                    o[j] = v[j];
        }
    }
    return o;
}

// The values of a plane over the triangle: at the canonical picture's corner, and their steps in x and y
struct Plane
{
    int32_t at, dx, dy;
    // from the value at the centre of the pixel `col` columns to the right
    Plane(int32_t value, uint32_t half, int32_t dx, int32_t dy, int32_t col)
        : at(int32_t(uint32_t(value) + half - uint32_t(dx) * col)), dx(dx), dy(dy)
    {}
};

// (xo, yo): the corner of the canonical picture
void tri(Ctx& c, uint16_t* dst, int32_t stride, const Clip& k, P a, P b, P e, int32_t xo, int32_t yo, const uint8_t* tex,
         const Plane& v, const Plane& l)
{
    const auto swap = [](P& p, P& q) {
        const P t = p;
        p = q;
        q = t;
    };
    if(b.y < a.y)
        swap(a, b);
    if(e.y < a.y)
        swap(a, e);
    if(e.y < b.y)
        swap(b, e);
    const int32_t dy = e.y - a.y;
    if(dy == 0)
        return;
    // Pixels whose centre is inside. Two triangles that share an edge use the same formula from the same end.
    const int32_t sl = slope(c.recip, e.x - a.x, dy);
    int32_t y = a.y < k.y0 ? k.y0 : a.y;
    const int32_t yEnd = e.y > k.y1 ? k.y1 : e.y;
    int32_t xl = a.x * 65536 + (sl >> 1) + (y - a.y) * sl + 0x7FFF;
    STAT(++c.tris;)
    while(y < yEnd)
    {
        const bool upper = y < b.y;
        const P s = upper ? a : b, f = upper ? b : e;
        const int32_t stop = f.y > yEnd ? yEnd : f.y;
        const int32_t ss = slope(c.recip, f.x - s.x, f.y - s.y);
        int32_t xs = s.x * 65536 + (ss >> 1) + (y - s.y) * ss + 0x7FFF;
        for(; y < stop; ++y, xl += sl, xs += ss)
        {
            int32_t x0 = xl >> 16, x1 = xs >> 16;
            if(x0 > x1)
            {
                const int32_t t = x0;
                x0 = x1;
                x1 = t;
            }
            if(x1 > k.x1)
                x1 = k.x1;
            // The groups of 4 with one light start at the row's real start, not at the clip
            const int32_t skip = x0 < k.x0 ? k.x0 - x0 : 0;
            int32_t n = x1 - x0 - skip;
            if(n <= 0)
                continue;
            STAT(++c.rows; c.pixels += n;)
            const int32_t ry = y - yo;
            int32_t col = x0 - xo;
            uint32_t L = uint32_t(l.at) + uint32_t(ry) * l.dy + uint32_t(col + (skip & ~3)) * l.dx;
            col += skip;
            uint32_t V = uint32_t(v.at) + uint32_t(ry) * v.dy + uint32_t(col) * v.dx;
            uint16_t* d = dst + y * stride + x0 + skip;
            const uint8_t* p = tex + col * ROWS;
            if(skip & 3)
            {
                const int32_t rest = 4 - (skip & 3), lead = n < rest ? n : rest;
                span(d, lead, p, V, v.dx, L, 0, c.light);
                n -= lead;
                if(!n)
                    continue;
                d += lead;
                p += lead * ROWS;
                V += uint32_t(lead) * v.dx;
                L += uint32_t(l.dx) * 4;
            }
            span(d, n, p, V, v.dx, L, int32_t(uint32_t(l.dx) * 4), c.light);
        }
    }
}

inline void anim(Ctx& c, const Clip& k, unsigned t, int32_t x0, int32_t x1)
{
    if(!(c.animMask >> t & 1))
        return;
    x0 = x0 < k.x0 ? 0 : (x0 - k.x0) >> 6;
    x1 = ((x1 > k.x1 ? k.x1 : x1) - 1 - k.x0) >> 6;
    for(; x0 <= x1; ++x0)
        c.animCols |= 1u << x0;
}

// Fixed point as span() wants it. A plane's value outside of its triangle may
// need more bits than there are: the sums wrap, and inside they are right.
// Steps of up to 130 (v) and 8000 (light) a pixel fit, more than the thinnest triangle has.
inline int32_t fixV(float v)
{
    return int32_t(uint32_t(int32_t(v * float((ROWS - 1) << (24 - VSH)))) << 8);
}
inline int32_t fixL(float l)
{
    return int32_t(uint32_t(int32_t(l * ((LEVELS - 1) / 255.f * 1048576.f))) << 5);
}
constexpr uint32_t HALF_ROW = 1u << (31 - VSH), HALF_LEVEL = 1u << 24;

void triangles(Ctx& c, uint16_t* dst, int32_t stride, const Clip& k, int32_t ox, int32_t oy)
{
    const int32_t yFirst = floorDiv(oy + k.y0, TRH) - 1, yLast = floorDiv(oy + k.y1 + c.maxAlt * HF, TRH) + 1;
    const int32_t xFirst = floorDiv(ox + k.x0, TRW) - 1, xLast = floorDiv(ox + k.x1, TRW) + 1;
    for(int32_t my = yFirst; my <= yLast; ++my)
    {
        const int32_t wy = wrap(my, c.h);
        const bool odd = wy & 1; // as my's: the height of a map is even
        const Node* r0 = c.nodes + wy * c.w;
        const Node* r1 = c.nodes + (wy + 1 == c.h ? 0 : wy + 1) * c.w;
        const Node* rn = c.nodes + (wy == 0 ? c.h - 1 : wy - 1) * c.w;
        int32_t wx = wrap(xFirst, c.w);
        const int32_t sy = my * TRH - oy;
        int32_t sx = xFirst * TRW + (odd ? TRW / 2 : 0) - ox;
        for(int32_t mx = xFirst; mx <= xLast; ++mx, sx += TRW)
        {
            const int32_t east = wx + 1 == c.w ? 0 : wx + 1, west = wx == 0 ? c.w - 1 : wx - 1;
            const int32_t sw = odd ? wx : west, se = odd ? east : wx;
            const Node &N = r0[wx], &E = r0[east], &W = r0[west], &SW = r1[sw], &SE = r1[se], &NE = rn[se];
            wx = east;
            const int32_t yN = sy - N.alt * HF, yE = sy - E.alt * HF, yW = sy + TRH - SW.alt * HF,
                          yS = sy + TRH - SE.alt * HF;
            const auto visible = [&k](int32_t a, int32_t b, int32_t e) {
                return (a > k.y0 || b > k.y0 || e > k.y0) && (a < k.y1 || b < k.y1 || e < k.y1);
            };
            const float lN = N.light, lE = E.light, lW = SW.light, lS = SE.light;

            // N on top, SW and SE below: v = (2 (y - yN) - (x - 28) (yS - yW) / 28) / hr, 0 at N and 1 at the flat side
            const int32_t hr = yW + yS - 2 * yN;
            if(hr != 0 && sx - TRW / 2 < k.x1 && sx + TRW / 2 > k.x0 && visible(yN, yW, yS))
            {
                anim(c, k, N.t1, sx - TRW / 2, sx + TRW / 2);
                const float inv = 1.f / hr, vy = 2.f * inv, vx = -(float(yS - yW) / 28.f) * inv;
                const float lv = (lW + lS) * .5f - lN, lx = (lS - lW) * (1.f / 56.f);
                const float v0 = .5f * (vx + vy);
                const Plane v(fixV(v0), HALF_ROW, fixV(vx), fixV(vy), TRW / 2);
                const Plane l(fixL(lN + lv * v0 + lx * .5f), HALF_LEVEL, fixL(lx + lv * vx), fixL(lv * vy), TRW / 2);
                const uint8_t* tex = composite(c, N.t1, 0, c.edgeOver[W.t2 * 32 + N.t1], c.edgeOver[N.t2 * 32 + N.t1],
                                               c.edgeOver[SW.t2 * 32 + N.t1]);
                tri(c, dst, stride, k, {sx, yN}, {sx - TRW / 2, yW}, {sx + TRW / 2, yS}, sx - TRW / 2, yN, tex, v, l);
            }
            // N and E on top, SE below: v = (2 (y - yN) - x (yE - yN) / 28) / hu, 0 at the flat side and 1 at SE
            const int32_t hu = 2 * yS - yN - yE;
            if(hu != 0 && sx < k.x1 && sx + TRW > k.x0 && visible(yN, yE, yS))
            {
                anim(c, k, N.t2, sx, sx + TRW);
                const float inv = 1.f / hu, vy = 2.f * inv, vx = -(float(yE - yN) / 28.f) * inv;
                const float lv = lS - (lN + lE) * .5f, lx = (lE - lN) * (1.f / 56.f);
                const float v0 = .5f * (vx + vy);
                const Plane v(fixV(v0), HALF_ROW, fixV(vx), fixV(vy), 0);
                const Plane l(fixL(lN + lv * v0 + lx * .5f), HALF_LEVEL, fixL(lx + lv * vx), fixL(lv * vy), 0);
                const uint8_t* tex = composite(c, N.t2, 1, c.edgeOver[N.t1 * 32 + N.t2], c.edgeOver[E.t1 * 32 + N.t2],
                                               c.edgeOver[NE.t1 * 32 + N.t2]);
                tri(c, dst, stride, k, {sx, yN}, {sx + TRW, yE}, {sx + TRW / 2, yS}, sx, yN, tex, v, l);
            }
        }
    }
}

// One road: its picture on the parallelogram p, p+b, p+b+e, p+e. b runs over
// the 16 texels, e over the 64. The light goes from l0 to l1.
void road(const Ctx& c, uint16_t* dst, int32_t stride, const Clip& k, P p, P b, P e, const uint8_t* tex, int32_t l0,
          int32_t l1)
{
    const int32_t det = e.x * b.y - e.y * b.x;
    if(!det)
        return;
    const P q[4] = {p, {p.x + b.x, p.y + b.y}, {p.x + b.x + e.x, p.y + b.y + e.y}, {p.x + e.x, p.y + e.y}};
    int32_t top = q[0].y, bot = q[0].y;
    for(const P& i : q)
    {
        top = i.y < top ? i.y : top;
        bot = i.y > bot ? i.y : bot;
    }
    top = top < k.y0 ? k.y0 : top;
    bot = bot > k.y1 ? k.y1 : bot;
    if(top >= bot)
        return;
    // s runs along e, t along b, both 0..1. U and V have 16 bits below a texel, L 16 bits below a level.
    // Many pixel centres are exactly on an edge: a 64th of a texel keeps those from wrapping to the other side.
    const float inv = 1.f / det;
    const float sx = b.y * inv, sy = -b.x * inv, tx = -e.y * inv, ty = e.x * inv;
    const float us = ROAD_W * 65536.f - 2048, vs = 16 * 65536.f - 2048, ls = (l1 - l0) * ((LEVELS - 1) / 255.f * 65536.f);
    const float lat = l0 * ((LEVELS - 1) / 255.f * 65536.f) + 32768.f;
    const int32_t dU = int32_t(sx * us), dV = int32_t(tx * vs), dL = int32_t(sx * ls);
    for(int32_t y = top; y < bot; ++y)
    {
        int32_t x0 = 0x7fffffff, x1 = -0x7fffffff;
        for(int i = 0; i < 4; ++i)
        {
            const P &q0 = q[i], &q1 = q[(i + 1) & 3], &hi = q0.y > q1.y ? q1 : q0, &lo = q0.y > q1.y ? q0 : q1;
            if(y < hi.y || y >= lo.y)
                continue;
            const int32_t sl = slope(c.recip, lo.x - hi.x, lo.y - hi.y);
            const int32_t x = (hi.x * 65536 + (sl >> 1) + (y - hi.y) * sl + 0x7FFF) >> 16;
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
        }
        // From the row's real start, for the same rounding in every clip
        const float fx = x0 + .5f - p.x, fy = y + .5f - p.y, s = sx * fx + sy * fy, t = tx * fx + ty * fy;
        int32_t U = int32_t(s * us) + 1024, V = int32_t(t * vs) + 1024, L = int32_t(lat + s * ls);
        if(x0 < k.x0)
        {
            const int32_t skip = k.x0 - x0;
            U += skip * dU;
            V += skip * dV;
            L += skip * dL;
            x0 = k.x0;
        }
        x1 = x1 > k.x1 ? k.x1 : x1;
        uint16_t* d = dst + y * stride + x0;
        for(int32_t n = x1 - x0; n > 0; --n, ++d, U += dU, V += dV, L += dL)
        {
            const unsigned i = tex[(U >> 16 & 63) | (V >> 10 & 0x3C0)];
            if(i)
                *d = c.light[(L >> 8 & 0x3F00) | i];
        }
    }
}

void roads(const Ctx& c, uint16_t* dst, int32_t stride, const Clip& k, int32_t ox, int32_t oy)
{
    // A road reaches 6 pixels past its two nodes
    const int32_t yFirst = floorDiv(oy + k.y0 - 6, TRH) - 1, yLast = floorDiv(oy + k.y1 + 6 + c.maxAlt * HF, TRH) + 1;
    const int32_t xFirst = floorDiv(ox + k.x0 - 6, TRW) - 2, xLast = floorDiv(ox + k.x1 + 6, TRW) + 1;
    const auto eachRoad = [&](auto&& f) {
        for(int32_t my = yFirst; my <= yLast; ++my)
        {
            const int32_t wy = wrap(my, c.h);
            const uint8_t* row = c.roads + wy * c.w;
            int32_t wx = wrap(xFirst, c.w);
            for(int32_t mx = xFirst; mx <= xLast; ++mx, wx = wx + 1 == c.w ? 0 : wx + 1)
            {
                if(!row[wx])
                    continue;
                const bool odd = wy & 1;
                const int32_t east = wx + 1 == c.w ? 0 : wx + 1, west = wx == 0 ? c.w - 1 : wx - 1;
                const Node* r0 = c.nodes + wy * c.w;
                const Node* rn = c.nodes + (wy == 0 ? c.h - 1 : wy - 1) * c.w;
                const Node* rs = c.nodes + (wy + 1 == c.h ? 0 : wy + 1) * c.w;
                const Node& N = r0[wx];
                const P at{mx * TRW + (odd ? TRW / 2 : 0) - ox, my * TRH - oy - N.alt * HF};
                for(int dir = 0; dir < 3; ++dir)
                {
                    const unsigned type = row[wx] >> (2 * dir) & 3;
                    if(!type)
                        continue;
                    // The other end, and the terrains left and right of the road
                    const Node& to = dir == 0 ? r0[east] : dir == 1 ? rs[odd ? east : wx] : rs[odd ? wx : west];
                    const unsigned left = dir == 0 ? rn[odd ? east : wx].t1 : dir == 1 ? N.t2 : N.t1;
                    const unsigned right = dir == 0 ? N.t2 : dir == 1 ? N.t1 : r0[west].t2;
                    const bool mountain = (c.mountainMask >> left | c.mountainMask >> right) & 1;
                    const P step{dir == 0 ? TRW : dir == 1 ? TRW / 2 : -TRW / 2, (dir == 0 ? 0 : TRH) - (to.alt - N.alt) * HF};
                    f(type == 3 ? 2u : mountain ? 3u : type - 1, dir, at, step, N.light, to.light);
                }
            }
        }
    };
    // Upstream draws one kind after another, so crossings look the same only in that order
    unsigned kinds = 0;
    eachRoad([&](unsigned kind, int, P, P, int32_t, int32_t) { kinds |= 1u << kind; });
    for(unsigned pass = 0; pass < ROAD_KINDS; ++pass)
    {
        if(!(kinds >> pass & 1))
            continue;
        eachRoad([&](unsigned kind, int dir, P at, P step, int32_t l0, int32_t l1) {
            if(kind != pass)
                return;
            // Corners as in upstream's drawWays: the start, the way to the other side, the end's shift
            static constexpr P start[3] = {{0, -3}, {2, -4}, {4, 2}}, side[3] = {{0, 6}, {-6, 6}, {-6, -6}},
                               end[3] = {{3, 0}, {4, 4}, {-4, 4}};
            road(c, dst, stride, k, {at.x + start[dir].x, at.y + start[dir].y}, side[dir],
                 {step.x + end[dir].x, step.y + end[dir].y}, c.roadTex + pass * ROAD_PIC, l0, l1);
        });
    }
}
} // namespace

void makeRecip(int32_t recip[RECIPS])
{
    recip[0] = 0;
    for(int32_t i = 1; i < RECIPS; ++i)
        recip[i] = 65536 / i;
}

void draw(Ctx& c, uint16_t* dst, int32_t stride, const Clip& clip, int32_t ox, int32_t oy)
{
    triangles(c, dst, stride, clip, ox, oy);
    roads(c, dst, stride, clip, ox, oy);
}
} // namespace terr
