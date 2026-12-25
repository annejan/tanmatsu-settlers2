#include "TerrainRenderer.h"
#include "Loader.h"
#include "RttrForeachPt.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "drivers/VideoDriverWrapper.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "world/MapGeometry.h"
#include "gameData/TerrainDesc.h"
#include "gameData/EdgeDesc.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/ArchivItem_PaletteAnimation.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>

using namespace terr;
namespace {
constexpr float LMAX = 1.5523f; // the engine's highest factor: shadow 128
constexpr int BW = 64, BH = 32, GX = 16, GY = 32 /* the badge: 16 */, CW = BW * GX, CH = BH * GY; // cached picture 1024 x 512 on the badge
int floorDiv(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }
struct Tile { int x = 0x7fffffff, y = 0; bool dirty = true, anim = false; uint16_t frame = 0; };
} // namespace

struct TerrainRenderer::Impl
{
    Ctx c{};
    std::vector<uint16_t> light = std::vector<uint16_t>(LEVELS * 256);
    std::vector<uint8_t> base, over, comp = std::vector<uint8_t>(SLOTS * PIC), edgeOver = std::vector<uint8_t>(1024), roadTex;
    std::vector<Slot> slots = std::vector<Slot>(SLOTS);
    std::vector<DescIdx<TerrainDesc>> local; // local number -> description
    std::vector<uint8_t> water, mountain;
    std::array<std::array<uint8_t, 3>, 256> pal{};
    struct Anim { uint8_t first, n; unsigned frame; };
    std::vector<Anim> anims;
    uint16_t animFrame = 0;
    std::vector<uint16_t> cache = std::vector<uint16_t>(CW * CH), out;
    std::array<Tile, GX * GY> tiles;
    Position last{0, 0}, turn{0, 0};
    std::vector<MapPoint> changed;
    bool allChanged = true;
    unsigned tex = 0;
    unsigned drawnTiles = 0, frames = 0; double ms = 0;

    uint16_t color(unsigned i, unsigned level) const
    {
        const float f = level * (LMAX / (LEVELS - 1));
        const auto q = [&](int k, int m) { return unsigned(std::min(255.f, pal[i][k] * f) * m / 255.f + .5f); };
        return uint16_t(q(0, 31) << 11 | q(1, 63) << 5 | q(2, 31));
    }
    void setColor(unsigned to, unsigned from) { for(int l = 0; l < LEVELS; ++l) light[l * 256 + to] = color(from, l); }
};

TerrainRenderer::TerrainRenderer() : size_(0, 0) {}
TerrainRenderer::~TerrainRenderer() = default;

void TerrainRenderer::init(const MapExtent& size)
{
    size_ = size;
    nodes.assign(size.x * size.y, Node{});
    roads.assign(nodes.size(), 0);
    impl = std::make_unique<Impl>();
}

MapPoint TerrainRenderer::convertCoords(const Position pt, Position* offset) const
{
    const MapPoint r = makeMapPoint(pt, size_);
    if(offset)
        *offset = (pt - r) * Extent(TR_W, TR_H);
    return r;
}

PointF TerrainRenderer::getNeighbourVertexPos(const MapPoint pt, const Direction dir) const
{
    Position offset;
    const MapPoint t = convertCoords(::getNeighbour(Position(pt), dir), &offset);
    return getVertexPos(t) + PointF(offset);
}

void TerrainRenderer::updateLight(const MapPoint pt, const GameWorldViewer& gwv)
{
    const float s = gwv.getNode(pt).shadow;
    float clr = -1.f / 65536.f * s * s + 1.f / 90.f * s + .38f;
    const Visibility v = gwv.getVisibility(pt);
    if(v == Visibility::Invisible) clr = 0.f;
    else if(v == Visibility::FogOfWar) clr *= .5f;
    nodes[idx(pt)].light = uint8_t(clr * (255.f / LMAX) + .5f);
}

void TerrainRenderer::build(const GameWorldViewer& gwv)
{
    Impl& m = *impl;
    const WorldDescription& desc = gwv.getWorld().getDescription();
    std::map<uint8_t, uint8_t> num;
    const auto localOf = [&](DescIdx<TerrainDesc> t) {
        const auto r = num.emplace(t.value, uint8_t(m.local.size()));
        if(r.second) m.local.push_back(t);
        return r.first->second;
    };
    RTTR_FOREACH_PT(MapPoint, size_)
    {
        Node& n = nodes[idx(pt)];
        const MapNode& w = gwv.getNode(pt);
        n.alt = w.altitude; n.t1 = localOf(w.t1); n.t2 = localOf(w.t2);
        updateLight(pt, gwv);
    }
    if(m.local.size() > 32) throw std::runtime_error("more than 32 terrain types on a map");
    std::map<uint8_t, uint8_t> edges; std::vector<const EdgeDesc*> edgeList;
    std::string file;
    glArchivItem_Bitmap* img = nullptr;
    const auto texel = [&](int x, int y) { return img->getPixelClrIdx(uint16_t(std::clamp(x, 0, img->getWidth() - 1)), uint16_t(std::clamp(y, 0, img->getHeight() - 1))); };
    const auto image = [&](const std::string& path) {
        if(path == file) return;
        if(!file.empty()) throw std::runtime_error("terrain from two texture files"); // one landscape per map: MapLoader.cpp:232
        file = path;
        img = LOADER.getImageN(ResourceId::make(bfs::path(path)), 0);
        if(!img) throw std::runtime_error("no texture " + path);
        for(unsigned i = 0; i < 256; ++i) { const auto c = img->getPalette()->get(uint8_t(i)); m.pal[i] = {c.r, c.g, c.b}; }
        m.pal[img->getPalette()->getTransparentIdx()] = {0, 0, 0}; // upstream: alpha 0, colour 0, blending off
    };
    const size_t nt = m.local.size();
    m.base.resize(nt * 2 * PIC); m.water.resize(nt); m.mountain.resize(nt);
    bool used[256] = {true};
    for(size_t t = 0; t < nt; ++t)
    {
        const TerrainDesc& d = desc.get(m.local[t]);
        image(d.texturePath);
        m.water[t] = d.kind == TerrainKind::Water; m.mountain[t] = d.kind == TerrainKind::Mountain;
        if(!!d.edgeType && edges.emplace(d.edgeType.value, uint8_t(edgeList.size())).second) edgeList.push_back(&desc.get(d.edgeType));
        if(d.palAnimIdx >= 0)
        {
            const auto* a = dynamic_cast<const libsiedler2::ArchivItem_PaletteAnimation*>(LOADER.getArchive(ResourceId::make(bfs::path(file)))[d.palAnimIdx]);
            if(a)
            {
                m.c.animMask |= 1u << t;
                if(std::none_of(m.anims.begin(), m.anims.end(), [&](const auto& x) { return x.first == a->firstClr; }))
                    m.anims.push_back({a->firstClr, uint8_t(a->lastClr - a->firstClr + 1), 0});
            }
        }
        for(int u = 0; u < 2; ++u)
        {
            const TerrainDesc::Triangle c = u ? d.getUSDTriangle() : d.getRSUTriangle();
            for(int x = 0; x < COLS; ++x)
                for(int v = 0; v < ROWS; ++v)
                {
                    const float tv = u ? 1 - v / float(ROWS - 1) : v / float(ROWS - 1);
                    const float cx = std::clamp(std::min(x, 55) + .5f, 28 - 28 * tv, 28 + 28 * tv), lx = (cx - 28) / 56;
                    const PointF mid = (c.left + c.right) / 2.f, p = c.tip + (mid - c.tip) * tv + (c.right - c.left) * lx;
                    const uint8_t q = texel(int(p.x), int(p.y));
                    used[q] = true;
                    m.base[(t * 2 + u) * PIC + x * ROWS + v] = q;
                }
        }
    }
    m.over.assign(edgeList.size() * 6 * PIC, 0);
    for(size_t e = 0; e < edgeList.size(); ++e)
    {
        image(edgeList[e]->texturePath);
        const Rect r = edgeList[e]->posInTexture;
        const int w = r.getSize().x, h = r.getSize().y;
        for(int u = 0; u < 2; ++u)
            for(int s = 0; s < 3; ++s)
            {
                const PointF T(28, u ? 1.f : 0.f), L(0, u ? 0.f : 1.f), R(56, u ? 0.f : 1.f), C(28, u ? 1 / 3.f : 2 / 3.f);
                const PointF A = s == 1 ? T : L, B = s == 0 ? T : R;
                const float det = (B.x - A.x) * (C.y - A.y) - (C.x - A.x) * (B.y - A.y);
                for(int x = 0; x < 56; ++x)
                    for(int v = 0; v < ROWS; ++v)
                    {
                        const float px = x + .5f - A.x, py = v / float(ROWS - 1) - A.y;
                        const float b = (px * (C.y - A.y) - (C.x - A.x) * py) / det, c = ((B.x - A.x) * py - px * (B.y - A.y)) / det;
                        if(b < 0 || c < 0 || b + c > 1) continue;
                        const uint8_t q = texel(r.left + std::min(w - 1, int((b + c * .5f) * w)), r.top + std::min(h - 1, int(c * h)));
                        used[q] = true;
                        m.over[((e * 2 + u) * 3 + s) * PIC + x * ROWS + v] = q;
                    }
            }
    }
    const LandscapeDesc& land = desc.get(desc.get(m.local[0]).landscape);
    m.roadTex.assign(4 * 1024, 0);
    for(unsigned i = 0; i < 4; ++i)
    {
        const auto& d = land.roadTexDesc[LandRoadType(i)];
        image(d.texturePath);
        for(int y = 0; y < 16; ++y) for(int x = 0; x < 64; ++x) { m.roadTex[i * 1024 + y * 64 + x] = texel(d.posInTexture.left + x, d.posInTexture.top + y); used[m.roadTex[i * 1024 + y * 64 + x]] = true; }
    }
    for(unsigned i = 0; i < 256; ++i) m.setColor(i, i);
    // Still pictures that use an animated colour stand still in the engine (swamp, ice, the water's edge): give them a free one
    std::array<uint8_t, 256> re; for(unsigned i = 0; i < 256; ++i) re[i] = uint8_t(i);
    unsigned freeC = 0;
    for(const auto& a : m.anims) for(unsigned i = a.first; i < unsigned(a.first + a.n); ++i)
    {
        while(freeC < 255 && used[freeC]) ++freeC;
        if(!used[freeC]) { used[freeC] = true; re[i] = uint8_t(freeC); m.setColor(freeC, i); }
    }
    for(size_t t = 0; t < nt; ++t) if(!(m.c.animMask >> t & 1)) for(int i = 0; i < 2 * PIC; ++i) m.base[t * 2 * PIC + i] = re[m.base[t * 2 * PIC + i]];
    for(auto& q : m.over) q = re[q];
    for(auto& q : m.roadTex) q = re[q];
    for(size_t a = 0; a < nt; ++a) for(size_t b = 0; b < nt; ++b)
    {
        const TerrainDesc &x = desc.get(m.local[a]), &y = desc.get(m.local[b]);
        m.edgeOver[a * 32 + b] = !x.edgeType || x.edgePriority <= y.edgePriority ? 0 : uint8_t(edges[x.edgeType.value] + 1);
    }
    Ctx& c = m.c;
    c.nodes = nodes.data(); c.w = size_.x; c.h = size_.y; c.light = m.light.data(); c.base = m.base.data(); c.over = m.over.data();
    c.edgeOver = m.edgeOver.data(); c.comp = m.comp.data(); c.slots = m.slots.data();
}

void TerrainRenderer::generateOpenGL(const GameWorldViewer& gwv) { init(gwv.getWorld().getSize()); build(gwv); }

void TerrainRenderer::altitudeChanged(const MapPoint pt, const GameWorldViewer& gwv)
{
    nodes[idx(pt)].alt = gwv.getNode(pt).altitude;
    visibilityChanged(pt, gwv);
}

void TerrainRenderer::visibilityChanged(const MapPoint pt, const GameWorldViewer& gwv)
{
    if(nodes.empty()) return;
    updateLight(pt, gwv);
    impl->changed.push_back(pt);
    for(const MapPoint nb : gwv.getNeighbours(pt)) { const uint8_t o = nodes[idx(nb)].light; updateLight(nb, gwv); if(o != nodes[idx(nb)].light) impl->changed.push_back(nb); }
    if(impl->changed.size() > 200) { impl->allChanged = true; impl->changed.clear(); }
}

void TerrainRenderer::updateAllColors(const GameWorldViewer& gwv)
{
    RTTR_FOREACH_PT(MapPoint, size_) updateLight(pt, gwv);
    impl->allChanged = true;
}

void TerrainRenderer::draw(const Position& firstPt, const Position& lastPt, const GameWorldViewer& gwv, unsigned* water) const
{
    Impl& m = *impl;
    Ctx& c = m.c;
    c.maxAlt = gwv.getMaxNodeAltitude();
    // What the port's GL shim keeps as two integers and a rectangle
    GLfloat mv[16]; glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    GLint sc[4], vp[4]; glGetIntegerv(GL_SCISSOR_BOX, sc); glGetIntegerv(GL_VIEWPORT, vp);
    const int W = vp[2], H = vp[3], ox = -int(mv[12]), oy = -int(mv[13]);
    const Clip k{std::max(0, sc[0]), std::max(0, H - sc[1] - sc[3]), std::min(W, sc[0] + sc[2]), std::min(H, H - sc[1])};
    m.out.resize(size_t(W) * H);
    const auto t0 = std::chrono::steady_clock::now();

    // Nodes in view: water share, roads that changed
    const auto mark = [&](const MapPoint p) { m.changed.push_back(p); };
    unsigned wet = 0;
    for(int y = firstPt.y; y <= lastPt.y; ++y) for(int x = firstPt.x; x <= lastPt.x; ++x)
    {
        const MapPoint p = makeMapPoint(Position(x, y), size_);
        const unsigned i = idx(p);
        wet += m.water[nodes[i].t1] + m.water[nodes[i].t2];
        const Visibility vis = gwv.getVisibility(p);
        uint8_t r = 0;
        for(const RoadDir d : helpers::EnumRange<RoadDir>{}) r |= uint8_t(gwv.getVisibleRoad(p, d, vis)) << (2 * unsigned(d));
        if(r != roads[i]) { const_cast<TerrainRenderer*>(this)->roads[i] = r; mark(p); }
    }
    if(water) { const Position d = lastPt - firstPt + Position(1, 1); *water = 100 * wet / (2 * d.x * d.y); }

    // Water and lava: turn their colours in the light table
    for(auto& a : m.anims)
    {
        const unsigned f = GAMECLIENT.getGlobalAnimation(a.n, 5 * a.n, 16, 0);
        if(f == a.frame) continue;
        a.frame = f;
        for(unsigned i = 0; i < a.n; ++i) m.setColor(a.first + i, a.first + (i + f) % a.n);
        ++m.animFrame;
    }

    const auto drawRoads = [&](uint16_t* dst, int stride, const Clip& q, int rx, int ry) {
        const int y0 = floorDiv(ry + q.y0, TRH) - 2, y1 = floorDiv(ry + q.y1 + c.maxAlt * HF, TRH) + 1, x0 = floorDiv(rx + q.x0, TRW) - 2, x1 = floorDiv(rx + q.x1, TRW) + 1;
        for(unsigned type = 0; type < 4; ++type) for(int y = y0; y <= y1; ++y) for(int x = x0; x <= x1; ++x)
        {
            Position off; const MapPoint p = convertCoords(Position(x, y), &off);
            const uint8_t r = roads[idx(p)];
            if(!r) continue;
            const Position s = Position(getVertexPos(p)) + off - Position(rx, ry);
            for(const RoadDir d : helpers::EnumRange<RoadDir>{})
            {
                const PointRoad pr = PointRoad(r >> (2 * unsigned(d)) & 3);
                if(pr == PointRoad::None) continue;
                const Node& n = nodes[idx(p)];
                // left and right of the road, World::getTerrain
                const unsigned le = d == RoadDir::East ? nodes[idx(makeMapPoint(::getNeighbour(Position(p), Direction::NorthEast), size_))].t1 : d == RoadDir::SouthEast ? n.t2 : n.t1;
                const unsigned ri = d == RoadDir::East ? n.t2 : d == RoadDir::SouthEast ? n.t1 : nodes[idx(makeMapPoint(::getNeighbour(Position(p), Direction::West), size_))].t2;
                const unsigned kind = pr == PointRoad::Boat ? 2 : m.mountain[le] || m.mountain[ri] ? 3 : pr == PointRoad::Donkey ? 1 : 0;
                if(kind != type) continue;
                Position off2; const MapPoint to = convertCoords(::getNeighbour(Position(x, y), toDirection(d)), &off2);
                const Position t = Position(getVertexPos(to)) + off2 - Position(rx, ry);
                static constexpr int A[3][6] = {{0, -3, 0, 6, 3, -3}, {2, -4, -6, 6, 6, 0}, {4, 2, -6, -6, 0, 6}}; // start, width, end corner
                const int* a = A[unsigned(d)];
                terr::road(c, dst, stride, q, s.x + a[0], s.y + a[1], a[2], a[3], t.x + a[4] - s.x - a[0], t.y + a[5] - s.y - a[1], &m.roadTex[type * 1024], n.light, nodes[idx(to)].light);
            }
        }
    };

    static const bool plain = getenv("TERR_NOCACHE") != nullptr;
    if(plain || (k.x1 - k.x0) * (k.y1 - k.y0) < W * H / 2 || k.x1 - k.x0 > CW - BW || k.y1 - k.y0 > CH - BH)
    {
        terr::draw(c, m.out.data(), W, k, ox, oy);
        drawRoads(m.out.data(), W, k, ox, oy);
    } else
    {
        // Keep the view's place continuous over the map's seam: the offset jumps there by one map size
        const Position mapPx(size_.x * TRW, size_.y * TRH);
        Position at(ox, oy);
        const auto near = [](int v, int l, int n) { v += floorDiv(l - v + n / 2, n) * n; return v; };
        at.x = near(at.x, m.last.x, mapPx.x); at.y = near(at.y, m.last.y, mapPx.y);
        m.last = at;
        if(m.allChanged) { for(auto& t : m.tiles) t.dirty = true; m.allChanged = false; m.changed.clear(); }
        for(const MapPoint p : m.changed)
        {
            // the pixels that this node's height, light or roads can reach
            const PointF v = getVertexPos(p);
            const int px = near(int(v.x), at.x + 400, mapPx.x), py = near(int(v.y), at.y + 240, mapPx.y);
            for(int by = floorDiv(py - 200, BH); by <= floorDiv(py + 200, BH); ++by) for(int bx = floorDiv(px - 64, BW); bx <= floorDiv(px + 64, BW); ++bx)
            { Tile& t = m.tiles[(by & (GY - 1)) * GX + (bx & (GX - 1))]; if(t.x == bx && t.y == by) t.dirty = true; }
        }
        m.changed.clear();
        const int bx0 = floorDiv(at.x + k.x0, BW), bx1 = floorDiv(at.x + k.x1 - 1, BW), by0 = floorDiv(at.y + k.y0, BH), by1 = floorDiv(at.y + k.y1 - 1, BH);
        for(int by = by0; by <= by1; ++by)
            for(int bx = bx0; bx <= bx1;)
            {
                const auto need = [&](int x) { const Tile& t = m.tiles[(by & (GY - 1)) * GX + (x & (GX - 1))]; return t.dirty || t.x != x || t.y != by || (t.anim && t.frame != m.animFrame); };
                if(!need(bx)) { ++bx; continue; }
                int e = bx + 1;
                while(e <= bx1 && (e & (GX - 1)) && need(e)) ++e; // a run ends at the picture's right side
                const int cx = (bx & (GX - 1)) * BW, cy = (by & (GY - 1)) * BH;
                const Clip q{cx, cy, cx + (e - bx) * BW, cy + BH};
                c.animCols = 0;
                terr::draw(c, m.cache.data(), CW, q, bx * BW - cx, by * BH - cy);
                drawRoads(m.cache.data(), CW, q, bx * BW - cx, by * BH - cy);
                for(int x = bx; x < e; ++x, ++m.drawnTiles) m.tiles[(by & (GY - 1)) * GX + (x & (GX - 1))] = {x, by, false, (c.animCols >> (x - bx) & 1) != 0, m.animFrame};
                bx = e;
            }
        // The badge: at most two rectangles a row band, by 2D-DMA
        for(int y = k.y0; y < k.y1; ++y)
        {
            const uint16_t* s = &m.cache[((at.y + y) & (CH - 1)) * CW];
            for(int x = k.x0; x < k.x1;) { const int sx = (at.x + x) & (CW - 1), n = std::min(CW - sx, int(k.x1) - x); std::memcpy(&m.out[y * W + x], s + sx, n * 2); x += n; }
        }
    }
    static const bool check = getenv("TERR_CHECK") != nullptr;
    if(check && !plain)
    {
        static std::vector<uint16_t> ref; static unsigned bad = 0, seen = 0; ref.assign(m.out.size(), 0);
        terr::draw(c, ref.data(), W, k, ox, oy); drawRoads(ref.data(), W, k, ox, oy);
        unsigned d = 0; int fx = 0, fy = 0;
        for(int y = k.y0; y < k.y1; ++y) for(int x = k.x0; x < k.x1; ++x) if([](int a, int b) { return std::abs((a >> 11) - (b >> 11)) > 2 || std::abs((a >> 5 & 63) - (b >> 5 & 63)) > 4 || std::abs((a & 31) - (b & 31)) > 2; }(ref[y * W + x], m.out[y * W + x])) { if(!d) { fx = x; fy = y; } ++d; }
        ++seen;
        if(d) { ++bad; fprintf(stderr, "check: frame %u view %d,%d: %u pixels differ, first %d,%d\n", m.frames, ox, oy, d, fx, fy); }
        if(seen % 200 == 0) fprintf(stderr, "check: %u of %u frames differ\n", bad, seen);
    }
    m.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if(++m.frames % 60 == 0) { fprintf(stderr, "terrain: %.3f ms a frame, %.1f tiles a frame, %u composites so far, view %d,%d\n", m.ms / 60, m.drawnTiles / 60., c.built, ox, oy); m.ms = 0; m.drawnTiles = 0; }

    // Host only: show the RGB565 picture through OpenGL
    if(!m.tex) glGenTextures(1, &m.tex);
    VIDEODRIVER.bindTexture(m.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, W, H, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, m.out.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPushMatrix(); glLoadIdentity(); glDisable(GL_BLEND); glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBegin(GL_QUADS); glTexCoord2f(0, 0); glVertex2f(0, 0); glTexCoord2f(0, 1); glVertex2f(0, float(H)); glTexCoord2f(1, 1); glVertex2f(float(W), float(H)); glTexCoord2f(1, 0); glVertex2f(float(W), 0); glEnd();
    glEnable(GL_BLEND); glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE); glPopMatrix();
    VIDEODRIVER.bindTexture(0);
}
