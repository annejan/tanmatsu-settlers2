#include "terr_core.h"
extern "C" { int32_t terr_recip[512]; }      // 65536 / dy
namespace terr {
namespace {
inline int32_t slope(int32_t dx, int32_t dy) { return dy < 512 ? dx * terr_recip[dy] : (dx * 65536) / dy; }

// One row: V is the texel row (VSH bits, then the fraction), L the light (level in bits 25..30, table row = L>>16 & 0x7E00)
__attribute__((noinline)) void span(uint16_t* d, int32_t n, const uint8_t* p, uint32_t V, int32_t dV, uint32_t L,
                                    int32_t dL, const uint16_t* tab)
{
    const char* const lt = reinterpret_cast<const char*>(tab);
    const uint32_t mask = 0x7E00;
#define PX(i)                                                             \
    {                                                                     \
        const uint32_t t = p[(V >> (32 - VSH)) + (i << VSH)];                     \
        V += dV;                                                          \
        d[i] = reinterpret_cast<const uint16_t*>(row)[t];                 \
    }
    if(dV == 0)
    {
        p += V >> (32 - VSH);
        while(n >= 4)
        {
            const char* row = lt + ((L >> 16) & mask);
            L += dL;
            const uint32_t a = p[0], b = p[ROWS], c = p[2 * ROWS], e = p[3 * ROWS];
            const uint16_t* r = reinterpret_cast<const uint16_t*>(row);
            d[0] = r[a]; d[1] = r[b]; d[2] = r[c]; d[3] = r[e];
            d += 4; p += 4 * ROWS; n -= 4;
        }
        const uint16_t* r = reinterpret_cast<const uint16_t*>(lt + ((L >> 16) & mask));
        while(n > 0) { *d++ = r[*p]; p += ROWS; --n; }
        return;
    }
    while(n >= 4)
    {
        const char* row = lt + ((L >> 16) & mask);
        L += dL;
        PX(0) PX(1) PX(2) PX(3)
        d += 4; p += 4 * ROWS; n -= 4;
    }
    const char* row = lt + ((L >> 16) & mask);
    while(n > 0) { PX(0) ++d; p += ROWS; --n; }
#undef PX
}

const uint8_t* composite(Ctx& c, unsigned t, unsigned usd, unsigned e0, unsigned e1, unsigned e2)
{
    const uint8_t* base = c.base + ((t * 2 + usd) << (6 + VSH));
    if(!(e0 | e1 | e2))
        return base;
    const uint32_t key = 0x80000000u | usd | t << 1 | e0 << 8 | e1 << 13 | e2 << 18;
    unsigned h = ((key * 2654435761u) >> 16) % (SLOTS / 4) * 4, best = h;
    for(unsigned i = h; i < h + 4; ++i)
    {
        if(c.slots[i].key == key) { c.slots[i].used = ++c.tick; return c.comp + (i << (6 + VSH)); }
        if(c.slots[i].used < c.slots[best].used) best = i;
    }
    c.slots[best] = {key, ++c.tick};
    ++c.built;
    uint8_t* o = c.comp + (best << (6 + VSH));
    for(int i = 0; i < PIC; ++i) o[i] = base[i];
    const unsigned e[3] = {e0, e1, e2};
    for(unsigned s = 0; s < 3; ++s)
        if(e[s])
        {
            const uint8_t* v = c.over + ((((e[s] - 1) * 2 + usd) * 3 + s) << (6 + VSH));
            for(int i = 0; i < PIC; ++i) if(v[i]) o[i] = v[i];
        }
    return o;
}

struct P { int32_t x, y; };
// a: corner on the left of the canonical picture's x = 0, tex column = x - xo
void tri(Ctx& c, uint16_t* dst, int32_t stride, const Clip& k, P a, P b, P e, int32_t xo, int32_t yo, const uint8_t* tex,
         int32_t V0, int32_t dVx, int32_t dVy, int32_t L0, int32_t dLx, int32_t dLy)
{
    if(b.y < a.y) { P t = a; a = b; b = t; }
    if(e.y < a.y) { P t = a; a = e; e = t; }
    if(e.y < b.y) { P t = b; b = e; e = t; }
    const int32_t dy = e.y - a.y;
    if(dy == 0 || e.y <= k.y0 || a.y >= k.y1) return;
    const int32_t sl = slope(e.x - a.x, dy);
    int32_t y = a.y < k.y0 ? k.y0 : a.y;
    const int32_t yEnd = e.y > k.y1 ? k.y1 : e.y;
    int32_t xl = (a.x << 16) + (sl >> 1) + (y - a.y) * sl + 0x7FFF;
    ++c.tris;
    while(y < yEnd)
    {
        P s, f; int32_t stop;
        if(y < b.y) { s = a; f = b; stop = b.y; } else { s = b; f = e; stop = e.y; }
        if(stop > yEnd) stop = yEnd;
        const int32_t ss = slope(f.x - s.x, f.y - s.y);
        int32_t xs = (s.x << 16) + (ss >> 1) + (y - s.y) * ss + 0x7FFF;
        for(; y < stop; ++y, xl += sl, xs += ss)
        {
            int32_t x0 = xl >> 16, x1 = xs >> 16;
            if(x0 > x1) { const int32_t t = x0; x0 = x1; x1 = t; }
            if(x0 < k.x0) x0 = k.x0;
            if(x1 > k.x1) x1 = k.x1;
            const int32_t n = x1 - x0;
            if(n <= 0) continue;
            ++c.rows; c.pixels += n;
            const int32_t col = x0 - xo, ry = y - yo;
            span(dst + y * stride + x0, n, tex + (col << VSH), uint32_t(V0) + uint32_t(ry) * dVy + uint32_t(col) * dVx, dVx,
                 uint32_t(L0) + uint32_t(ry) * dLy + uint32_t(col) * dLx, dLx * 4, c.light);
        }
    }
}
inline void anim(Ctx& c, const Clip& k, unsigned t, int32_t x0, int32_t x1)
{
    if(!(c.animMask >> t & 1)) return;
    x0 = x0 < k.x0 ? 0 : (x0 - k.x0) >> 6;
    x1 = ((x1 > k.x1 ? k.x1 : x1) - 1 - k.x0) >> 6;
    for(; x0 <= x1; ++x0) c.animCols |= 1u << x0;
}
inline int32_t wrap(int32_t v, int32_t n) { v %= n; return v < 0 ? v + n : v; }
} // namespace

void road(Ctx& c, uint16_t* dst, int32_t stride, const Clip& k, int32_t px, int32_t py, int32_t bx, int32_t by, int32_t ex,
          int32_t ey, const uint8_t* tex, int32_t l0, int32_t l1)
{
    const int32_t det = ex * by - ey * bx;
    if(!det) return;
    const P q[4] = {{px, py}, {px + bx, py + by}, {px + bx + ex, py + by + ey}, {px + ex, py + ey}};
    int32_t top = q[0].y, bot = q[0].y;
    for(int i = 1; i < 4; ++i) { if(q[i].y < top) top = q[i].y; if(q[i].y > bot) bot = q[i].y; }
    if(top < k.y0) top = k.y0;
    if(bot > k.y1) bot = k.y1;
    const float inv = 1.f / det;                 // s along e, t along b: both 0..1
    const float sx = by * inv, sy = -bx * inv, tx = -ey * inv, ty = ex * inv;
    const int32_t dU = int32_t(sx * 4194304.f), dV = int32_t(tx * 1048576.f), dL = int32_t(sx * (l1 - l0) * (63.f / 255.f) * 65536.f);
    for(int32_t y = top; y < bot; ++y)
    {
        int32_t x0 = 0x7fffffff, x1 = -0x7fffffff;
        for(int i = 0; i < 4; ++i)
        {
            const P *a = &q[i], *b = &q[(i + 1) & 3];
            if(a->y > b->y) { const P* t = a; a = b; b = t; }
            if(y < a->y || y >= b->y) continue;
            const int32_t sl = slope(b->x - a->x, b->y - a->y);
            const int32_t x = ((a->x << 16) + (sl >> 1) + (y - a->y) * sl + 0x7FFF) >> 16;
            if(x < x0) x0 = x;
            if(x > x1) x1 = x;
        }
        if(x0 < k.x0) x0 = k.x0;
        if(x1 > k.x1) x1 = k.x1;
        if(x0 >= x1) continue;
        const float fx = x0 + .5f - px, fy = y + .5f - py, s = sx * fx + sy * fy, t = tx * fx + ty * fy;
        int32_t U = int32_t(s * 4194304.f), V = int32_t(t * 1048576.f), L = int32_t((l0 + s * (l1 - l0)) * (63.f / 255.f) * 65536.f) + 32768;
        uint16_t* d = dst + y * stride + x0;
        for(int32_t n = x1 - x0; n; --n, ++d, U += dU, V += dV, L += dL)
        {
            const unsigned p = tex[(U >> 16 & 63) | (V >> 10 & 0x3C0)];
            if(p) *d = c.light[(L >> 8 & 0x3F00) | p];
        }
    }
}

void draw(Ctx& c, uint16_t* dst, int32_t stride, const Clip& k, int32_t ox, int32_t oy)
{
    auto fdiv = [](int32_t a, int32_t b) { return a >= 0 ? a / b : -((b - 1 - a) / b); };
    const int32_t yFirst = fdiv(oy + k.y0, TRH) - 1, yLast = fdiv(oy + k.y1 + c.maxAlt * HF, TRH) + 1;
    const int32_t xFirst = fdiv(ox + k.x0, TRW) - 1, xLast = fdiv(ox + k.x1, TRW) + 1;
    if(!terr_recip[1])
        for(int32_t i = 1; i < 512; ++i) terr_recip[i] = 65536 / i;
    // Fixed point with room for a plane's value outside its triangle; the shift wraps, the pixels inside are right
    const float VS = float((ROWS - 1) << (26 - VSH)); // v 0..1 -> ROWS - 1 texel rows
    const float LS = 63.f / 255.f * 4194304.f;       // light byte -> level, 22 bits below it
    auto fixV = [&](float v) { return int32_t(uint32_t(int32_t(v * VS)) << 6); };
    auto fixL = [&](float l) { return int32_t(uint32_t(int32_t(l * LS)) << 3); };
    constexpr int32_t HV = 1 << (31 - VSH), HL = 1 << 24;    // half a texel row, half a level
    for(int32_t my = yFirst; my <= yLast; ++my)
    {
        const int32_t wy = wrap(my, c.h), odd = wy & 1;
        // map height is even in every S2 map, so the parity of my and wy is the same
        const Node* r0 = c.nodes + wy * c.w;
        const Node* r1 = c.nodes + (wy + 1 == c.h ? 0 : wy + 1) * c.w;
        const Node* rn = c.nodes + (wy == 0 ? c.h - 1 : wy - 1) * c.w;
        int32_t wx = wrap(xFirst, c.w);
        const int32_t sy = my * TRH - oy;
        int32_t sx = xFirst * TRW + (odd ? TRW / 2 : 0) - ox;
        for(int32_t mx = xFirst; mx <= xLast; ++mx, sx += TRW)
        {
            const int32_t ex = wx + 1 == c.w ? 0 : wx + 1, we = wx == 0 ? c.w - 1 : wx - 1;
            const int32_t swx = odd ? wx : we, sex = odd ? ex : wx, nex = odd ? ex : wx;
            const Node &n = r0[wx], &E = r0[ex], &W = r0[we], &SW = r1[swx], &SE = r1[sex], &NE = rn[nex];
            wx = ex;
            const int32_t y0 = sy - n.alt * HF, yE = sy - E.alt * HF, yW = sy + TRH - SW.alt * HF, yS = sy + TRH - SE.alt * HF;
            // everything of this node above or below the clip?
            if((y0 <= k.y0 && yW <= k.y0 && yS <= k.y0 && yE <= k.y0) || (y0 >= k.y1 && yW >= k.y1 && yS >= k.y1 && yE >= k.y1))
                continue;
            const float l0 = n.light, lE = E.light, lW = SW.light, lS = SE.light;
            // RSU: n on top, SW and SE below. Canonical picture: x 0..56, tip at (28, 0)
            const int32_t hr = (yW - y0) + (yS - y0);
            if(hr != 0 && sx - 28 < k.x1 && sx + 28 > k.x0)
            {
                anim(c, k, n.t1, sx - 28, sx + 28);
                const float inv = 1.f / hr;            // v = (2*(y-y0) - (x-28)*(yS-yW)/28) / hr
                const float vy = 2.f * inv, vx = -(float(yS - yW) / 28.f) * inv;
                const float lv = (lW + lS) * .5f - l0, lxu = (lS - lW) * (1.f / 56.f);
                const float v0 = (.5f * vy) + (.5f - 28.f) * vx; // at column 0 of row y0
                const int32_t dVx = yS == yW ? 0 : fixV(vx);
                const uint8_t* tex = composite(c, n.t1, 0, c.edgeOver[W.t2 * 32 + n.t1], c.edgeOver[n.t2 * 32 + n.t1], c.edgeOver[SW.t2 * 32 + n.t1]);
                tri(c, dst, stride, k, {sx, y0}, {sx - 28, yW}, {sx + 28, yS}, sx - 28, y0, tex, fixV(v0) + HV, dVx,
                    fixV(vy), fixL(l0 + lv * v0 + lxu * (.5f - 28.f)) + HL, fixL(lxu + lv * vx), fixL(lv * vy));
            }
            // USD: n left, E right, SE below. Canonical picture: x 0..56, tip at (28, 64)
            const int32_t hu = 2 * yS - y0 - yE;
            if(hu != 0 && sx < k.x1 && sx + 56 > k.x0)
            {
                anim(c, k, n.t2, sx, sx + 56);
                const float inv = 1.f / hu;            // v = (2*(y-y0) - x*(yE-y0)/28) / hu
                const float vy = 2.f * inv, vx = -(float(yE - y0) / 28.f) * inv;
                const float lm = (l0 + lE) * .5f, lv = lS - lm, lxu = (lE - l0) * (1.f / 56.f);
                const float v0 = (.5f * vy) + .5f * vx;
                const int32_t dVx = yE == y0 ? 0 : fixV(vx);
                const uint8_t* tex = composite(c, n.t2, 1, c.edgeOver[n.t1 * 32 + n.t2], c.edgeOver[E.t1 * 32 + n.t2], c.edgeOver[NE.t1 * 32 + n.t2]);
                tri(c, dst, stride, k, {sx, y0}, {sx + 56, yE}, {sx + 28, yS}, sx, y0, tex, fixV(v0) + HV, dVx,
                    fixV(vy), fixL(l0 + lv * v0 + lxu * .5f) + HL, fixL(lxu + lv * vx), fixL(lv * vy));
            }
        }
    }
}
} // namespace terr
