// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: written again for the software renderer. This file
// makes the tables of port/terrain from the engine's descriptions and tells it
// what changed; port/terrain draws.

#include "TerrainRenderer.h"
#include "Loader.h"
#include "RttrForeachPt.h"
#include "helpers/EnumRange.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "rd2d.h"
#include "terr_cache.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "world/MapGeometry.h"
#include "gameData/EdgeDesc.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/ArchivItem_PaletteAnimation.h"
#include "s25util/Log.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <new>
#include <stdexcept>
#ifdef ESP_PLATFORM
#    include <esp_heap_caps.h>
#endif

using namespace terr;

static_assert(TRW == TR_W && TRH == TR_H && HF == HEIGHT_FACTOR);

namespace {
/// Upstream's highest factor of light, at shadow 128
constexpr float LIGHT_MAX = 1.5523f;

struct Free
{
    void operator()(void* p) const { std::free(p); }
};
template<class T>
using FastTable = std::unique_ptr<T[], Free>;

/// Memory for a table that is read for each pixel: internal RAM on the badge, when it has room
template<class T>
FastTable<T> allocFast(size_t count, const char* name)
{
    const size_t size = count * sizeof(T);
#ifdef ESP_PLATFORM
    // Drivers and task stacks need internal RAM later, and cannot use PSRAM
    constexpr size_t keepFree = 16 * 1024;
    void* p = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if(p && heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) < keepFree)
    {
        std::free(p);
        p = nullptr;
    }
    if(!p)
    {
        LOG.write("Terrain: no internal RAM for the %1% (%2% bytes), it is in PSRAM\n") % name % size;
        p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
#else
    (void)name;
    void* p = std::malloc(size);
#endif
    if(!p)
        throw std::bad_alloc();
    return FastTable<T>(static_cast<T*>(p));
}

/// What a core needs to draw. A second core gets a second one
struct Worker
{
    std::vector<uint8_t> comp = std::vector<uint8_t>(SLOTS * PIC);
    std::vector<Slot> slots = std::vector<Slot>(SLOTS);
    Ctx ctx;

    explicit Worker(const Ctx& shared) : ctx(shared)
    {
        ctx.comp = comp.data();
        ctx.slots = slots.data();
    }
};

/// Colours that move: `num` of them from `first` on
struct ColorAnim
{
    unsigned first, num, frame;
    std::vector<uint16_t> still; // [LEVELS][num]: as at frame 0
};
} // namespace

struct TerrainRenderer::Impl
{
    explicit Impl(const MapExtent& size) : roads(size.x * size.y), cache(size.x * TR_W, size.y * TR_H) {}
    ~Impl() { rd_need(RD_ALL); } // a copy may still read the cache

    std::vector<uint8_t> roads; // see Ctx
    std::vector<uint8_t> water; // for each terrain: is it water?
    std::vector<uint8_t> base, over, edgeOver, roadTex;
    FastTable<uint16_t> light = allocFast<uint16_t>(LEVELS * 256, "light table");
    FastTable<int32_t> recip = allocFast<int32_t>(RECIPS, "reciprocal table");
    std::vector<ColorAnim> anims;
    std::vector<Worker> workers;
    TileCache cache;

    void build(const WorldDescription& desc, const std::vector<DescIdx<TerrainDesc>>& terrains, Ctx& ctx);
    /// Turns the moving colours in the light table, when it is time
    void animate();
};

namespace {
/// The one picture file of a landscape, with a list of the colours that were taken from it
class TextureFile
{
public:
    std::array<bool, 256> used{};

    void open(const std::string& path)
    {
        if(path == path_)
            return;
        // MapLoader takes all terrains of a map from one landscape
        if(img_)
            throw std::runtime_error("Terrain from two texture files: '" + path_ + "' and '" + path + "'");
        path_ = path;
        img_ = LOADER.getImageN(ResourceId::make(bfs::path(path)), 0);
        if(!img_ || !img_->getPalette())
            throw std::runtime_error("Invalid texture '" + path + "'");
    }
    uint8_t texel(int x, int y)
    {
        const uint8_t c = img_->getPixelClrIdx(uint16_t(std::clamp(x, 0, img_->getWidth() - 1)),
                                               uint16_t(std::clamp(y, 0, img_->getHeight() - 1)));
        used[c] = true;
        return c;
    }
    const libsiedler2::ArchivItem_PaletteAnimation* animation(int idx) const
    {
        return dynamic_cast<const libsiedler2::ArchivItem_PaletteAnimation*>(
          LOADER.getArchive(ResourceId::make(bfs::path(path_)))[idx]);
    }
    /// The colour with light, rounded once like OpenGL does
    uint16_t color(unsigned idx, unsigned level) const
    {
        // Upstream draws terrain without blending, and clear pixels are black there
        if(idx == img_->getPalette()->getTransparentIdx())
            return 0;
        const auto c = img_->getPalette()->get(uint8_t(idx));
        const float f = level * (LIGHT_MAX / (LEVELS - 1));
        const auto scale = [f](uint8_t v, int max) { return unsigned(std::min(255.f, v * f) * max / 255.f + .5f); };
        return uint16_t(scale(c.r, 31) << 11 | scale(c.g, 63) << 5 | scale(c.b, 31));
    }

private:
    std::string path_;
    const glArchivItem_Bitmap* img_ = nullptr;
};

/// The triangle of a terrain as the canonical picture: usd is the one with the tip below
void makeTerrain(TextureFile& file, const TerrainDesc& desc, bool usd, uint8_t* out)
{
    const TerrainDesc::Triangle t = usd ? desc.getUSDTriangle() : desc.getRSUTriangle();
    const PointF mid = (t.left + t.right) / 2.f;
    for(int x = 0; x < COLS; ++x)
        for(int row = 0; row < ROWS; ++row)
        {
            // 0 at the tip, 1 at the flat side. Columns outside of the triangle repeat its edge
            const float v = usd ? 1 - row / float(ROWS - 1) : row / float(ROWS - 1);
            const float col = std::clamp(std::min(x, TRW - 1) + .5f, TRW / 2 * (1 - v), TRW / 2 * (1 + v));
            const PointF p = t.tip + (mid - t.tip) * v + (t.right - t.left) * ((col - TRW / 2) / TRW);
            out[x * ROWS + row] = file.texel(int(p.x), int(p.y));
        }
}

/// An edge on one side of a triangle: 0 left, 1 right, 2 flat. It covers the third between this side and the centre
void makeEdge(TextureFile& file, const EdgeDesc& desc, bool usd, int side, uint8_t* out)
{
    const Rect r = desc.posInTexture;
    const int w = r.getSize().x, h = r.getSize().y;
    const float tipRow = usd ? 1.f : 0.f;
    const PointF tip(TRW / 2, tipRow), left(0, 1 - tipRow), right(TRW, 1 - tipRow), centre(TRW / 2, usd ? 1 / 3.f : 2 / 3.f);
    const PointF a = side == 1 ? tip : left, b = (side == 0 ? tip : right) - a, c = centre - a;
    const float det = b.x * c.y - c.x * b.y;
    for(int x = 0; x < TRW; ++x)
        for(int row = 0; row < ROWS; ++row)
        {
            const float px = x + .5f - a.x, py = row / float(ROWS - 1) - a.y;
            const float u = (px * c.y - c.x * py) / det, v = (b.x * py - px * b.y) / det;
            if(u < 0 || v < 0 || u + v > 1)
                continue;
            out[x * ROWS + row] =
              file.texel(r.left + std::min(w - 1, int((u + v * .5f) * w)), r.top + std::min(h - 1, int(v * h)));
        }
}
} // namespace

void TerrainRenderer::Impl::build(const WorldDescription& desc, const std::vector<DescIdx<TerrainDesc>>& terrains,
                                  Ctx& ctx)
{
    TextureFile file;
    file.used[0] = true; // clear in edges and roads

    const size_t numT = terrains.size();
    water.resize(numT);
    base.resize(numT * 2 * PIC);
    std::map<uint8_t, unsigned> edgeNums; // description -> number + 1
    for(size_t t = 0; t < numT; ++t)
    {
        const TerrainDesc& d = desc.get(terrains[t]);
        file.open(d.texturePath);
        makeTerrain(file, d, false, &base[t * 2 * PIC]);
        makeTerrain(file, d, true, &base[(t * 2 + 1) * PIC]);
        water[t] = d.kind == TerrainKind::Water;
        if(d.kind == TerrainKind::Mountain)
            ctx.mountainMask |= 1u << t;
        if(!!d.edgeType)
            edgeNums.emplace(d.edgeType.value, unsigned(edgeNums.size() + 1));

        // Some terrains have an animation of colours that they do not use
        const auto* a = d.palAnimIdx >= 0 ? file.animation(d.palAnimIdx) : nullptr;
        if(!a || a->lastClr <= a->firstClr
           || std::none_of(&base[t * 2 * PIC], &base[t * 2 * PIC] + 2 * PIC,
                           [a](uint8_t c) { return c >= a->firstClr && c <= a->lastClr; }))
            continue;
        ctx.animMask |= 1u << t;
        if(std::none_of(anims.begin(), anims.end(), [a](const ColorAnim& x) { return x.first == a->firstClr; }))
            anims.push_back({a->firstClr, a->lastClr - a->firstClr + 1u, 0, {}});
    }
    if(edgeNums.size() > unsigned(MAX_EDGES))
        throw std::runtime_error("Too many terrain edges");

    over.assign(edgeNums.size() * 6 * PIC, 0);
    for(const auto& [idx, num] : edgeNums)
    {
        const EdgeDesc& d = desc.get(DescIdx<EdgeDesc>(idx));
        file.open(d.texturePath);
        for(int i = 0; i < 6; ++i)
            makeEdge(file, d, i >= 3, i % 3, &over[((num - 1) * 6 + i) * PIC]);
    }
    edgeOver.assign(MAX_TERRAINS * MAX_TERRAINS, 0);
    for(size_t a = 0; a < numT; ++a)
        for(size_t b = 0; b < numT; ++b)
        {
            const TerrainDesc &ta = desc.get(terrains[a]), &tb = desc.get(terrains[b]);
            if(!!ta.edgeType && ta.edgePriority > tb.edgePriority)
                edgeOver[a * MAX_TERRAINS + b] = uint8_t(edgeNums[ta.edgeType.value]);
        }

    const LandscapeDesc& landscape = desc.get(desc.get(terrains[0]).landscape);
    roadTex.resize(ROAD_KINDS * ROAD_PIC);
    for(const LandRoadType kind : helpers::enumRange<LandRoadType>())
    {
        const auto& d = landscape.roadTexDesc[kind];
        file.open(d.texturePath);
        for(int i = 0; i < ROAD_PIC; ++i)
            roadTex[unsigned(kind) * ROAD_PIC + i] =
              file.texel(d.posInTexture.left + i % ROAD_W, d.posInTexture.top + i / ROAD_W);
    }

    const auto setColor = [&](unsigned to, unsigned from) {
        for(int l = 0; l < LEVELS; ++l)
            light[l * 256 + to] = file.color(from, l);
    };
    for(unsigned i = 0; i < 256; ++i)
        setColor(i, i);

    // Swamp, ice and the water's edge use moving colours but stand still in
    // the game. Those pixels get a colour number that nothing uses.
    std::array<uint8_t, 256> number;
    for(unsigned i = 0; i < 256; ++i)
        number[i] = uint8_t(i);
    unsigned unused = 0;
    for(ColorAnim& a : anims)
        for(unsigned i = a.first; i < a.first + a.num; ++i)
        {
            if(!file.used[i])
                continue;
            while(unused < 256 && file.used[unused])
                ++unused;
            if(unused == 256)
            {
                LOG.write("Terrain: no free colour, a still colour will move\n");
                break;
            }
            number[i] = uint8_t(unused);
            setColor(unused++, i);
        }
    const auto renumber = [&number](uint8_t* p, size_t n) {
        for(size_t i = 0; i < n; ++i)
            p[i] = number[p[i]];
    };
    for(size_t t = 0; t < numT; ++t)
        if(!(ctx.animMask >> t & 1))
            renumber(&base[t * 2 * PIC], 2 * PIC);
    renumber(over.data(), over.size());
    renumber(roadTex.data(), roadTex.size());

    for(ColorAnim& a : anims)
        for(int l = 0; l < LEVELS; ++l)
            a.still.insert(a.still.end(), &light[l * 256 + a.first], &light[l * 256 + a.first] + a.num);

    makeRecip(recip.get());
    ctx.light = light.get();
    ctx.recip = recip.get();
    ctx.base = base.data();
    ctx.over = over.data();
    ctx.edgeOver = edgeOver.data();
    ctx.roads = roads.data();
    ctx.roadTex = roadTex.data();
    workers.emplace_back(ctx);
}

void TerrainRenderer::Impl::animate()
{
    bool changed = false;
    for(ColorAnim& a : anims)
    {
        const unsigned frame = GAMECLIENT.getGlobalAnimation(a.num, 5 * a.num, 16, 0); // We have 5/16 per frame
        if(frame == a.frame)
            continue;
        a.frame = frame;
        changed = true;
        for(int l = 0; l < LEVELS; ++l)
            for(unsigned i = 0; i < a.num; ++i)
                light[l * 256 + a.first + i] = a.still[l * a.num + (i + frame) % a.num];
    }
    if(changed)
        cache.nextAnimation();
}

TerrainRenderer::TerrainRenderer() : size_(0, 0) {}
TerrainRenderer::~TerrainRenderer() = default;

MapPoint TerrainRenderer::convertCoords(const Position pt, Position* offset) const
{
    const MapPoint ptOut = makeMapPoint(pt, size_);
    if(offset)
    {
        // We need the offset by which we shifted the point in screen units
        *offset = (pt - ptOut) * Extent(TR_W, TR_H);
    }
    return ptOut;
}

PointF TerrainRenderer::getNeighbourVertexPos(const MapPoint pt, const Direction dir) const
{
    // Note: We want the real neighbour point which might be outside of the map to get the offset right
    Position offset;
    const MapPoint t = convertCoords(::getNeighbour(Position(pt), dir), &offset);
    return getVertexPos(t) + PointF(offset);
}

bool TerrainRenderer::updateLight(const MapPoint pt, const GameWorldViewer& gwv)
{
    const auto shadow = static_cast<float>(gwv.getNode(pt).shadow);
    float clr = -1.f / (256.f * 256.f) * shadow * shadow + 1.f / 90.f * shadow + 0.38f;
    switch(gwv.getVisibility(pt))
    {
        case Visibility::Invisible: clr = 0.f; break;
        case Visibility::FogOfWar: clr /= 2; break;
        case Visibility::Visible: break;
    }
    const auto light = uint8_t(clr * (255.f / LIGHT_MAX) + .5f);
    const bool changed = nodes_[getIdx(pt)].light != light;
    nodes_[getIdx(pt)].light = light;
    return changed;
}

void TerrainRenderer::nodeChanged(const MapPoint pt) const
{
    // Its height, light and roads show in the triangles around it. A road is up to 6 pixels wider than those
    int top = pt.y * TR_H - nodes_[getIdx(pt)].alt * HEIGHT_FACTOR, bottom = top;
    for(const Direction dir : helpers::EnumRange<Direction>{})
    {
        const Position nb = ::getNeighbour(Position(pt), dir);
        const int y = nb.y * TR_H - nodes_[getIdx(makeMapPoint(nb, size_))].alt * HEIGHT_FACTOR;
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    }
    const int x = pt.x * TR_W + (pt.y & 1) * (TR_W / 2);
    impl_->cache.mark(x - TR_W - 6, top - 6, x + TR_W + 6, bottom + 6);
}

void TerrainRenderer::generateOpenGL(const GameWorldViewer& gwv)
{
    // Free the last map first: both together may not fit
    impl_.reset();
    nodes_ = {};

    size_ = gwv.getWorld().getSize();
    nodes_.resize(size_.x * size_.y);
    std::vector<DescIdx<TerrainDesc>> terrains;
    const auto numberOf = [&terrains](const DescIdx<TerrainDesc> t) {
        const auto it = std::find(terrains.begin(), terrains.end(), t);
        const auto num = uint8_t(it - terrains.begin());
        if(it == terrains.end())
            terrains.push_back(t);
        return num;
    };
    RTTR_FOREACH_PT(MapPoint, size_)
    {
        const MapNode& node = gwv.getNode(pt);
        nodes_[getIdx(pt)] = {node.altitude, 0, numberOf(node.t1), numberOf(node.t2)};
        updateLight(pt, gwv);
        if(terrains.size() > unsigned(MAX_TERRAINS))
            throw std::runtime_error("Too many terrain types on this map");
    }

    auto impl = std::make_unique<Impl>(size_);
    Ctx ctx{};
    ctx.nodes = nodes_.data();
    ctx.w = size_.x;
    ctx.h = size_.y;
    impl->build(gwv.getWorld().getDescription(), terrains, ctx);
    impl_ = std::move(impl);
}

void TerrainRenderer::altitudeChanged(const MapPoint pt, const GameWorldViewer& gwv)
{
    if(!impl_)
        return;
    nodeChanged(pt); // where it was
    nodes_[getIdx(pt)].alt = gwv.getNode(pt).altitude;
    // The shading of the points around may have changed too
    visibilityChanged(pt, gwv);
}

void TerrainRenderer::visibilityChanged(const MapPoint pt, const GameWorldViewer& gwv)
{
    if(!impl_)
        return;
    updateLight(pt, gwv);
    nodeChanged(pt);
    for(const MapPoint nb : gwv.getNeighbours(pt))
        if(updateLight(nb, gwv))
            nodeChanged(nb);
}

void TerrainRenderer::updateAllColors(const GameWorldViewer& gwv)
{
    if(!impl_)
        return;
    RTTR_FOREACH_PT(MapPoint, size_)
        updateLight(pt, gwv);
    impl_->cache.markAll();
}

void TerrainRenderer::draw(const Position& firstPt, const Position& lastPt, const GameWorldViewer& gwv,
                           unsigned* water) const
{
    Impl& m = *impl_;

    // The engine has no callback for roads, so compare those in view
    unsigned waterCount = 0;
    for(int y = firstPt.y; y <= lastPt.y; ++y)
        for(int x = firstPt.x; x <= lastPt.x; ++x)
        {
            const MapPoint pt = makeMapPoint(Position(x, y), size_);
            const unsigned idx = getIdx(pt);
            waterCount += m.water[nodes_[idx].t1] + m.water[nodes_[idx].t2];
            const Visibility visibility = gwv.getVisibility(pt);
            unsigned roads = 0;
            for(const RoadDir dir : helpers::EnumRange<RoadDir>{})
                roads |= unsigned(gwv.getVisibleRoad(pt, dir, visibility)) << (2 * unsigned(dir));
            if(roads != m.roads[idx])
            {
                m.roads[idx] = uint8_t(roads);
                nodeChanged(pt);
            }
        }
    if(water)
    {
        // For each point there are 2 tiles added (USD, RSU) so we have 2 times the tiles as the number of points.
        const Position diff = lastPt - firstPt + Position(1, 1);
        *water = 100 * waterCount / (2 * prodOfComponents(diff));
    }

    m.animate();

    // The last copy must be done before the cache changes. Open lines from a clearScreen() are painted here too.
    rd_need(RD_ALL);
    const rd_target& screen = rd_screen;
    const Clip clip{screen.cx0, screen.cy0, screen.cx1, screen.cy1};
    const int width = clip.x1 - clip.x0, height = clip.y1 - clip.y0;
    if(!screen.px || width <= 0 || height <= 0)
        return;
    Ctx& ctx = m.workers.front().ctx;
    ctx.maxAlt = gwv.getMaxNodeAltitude();

    // The windows with a second view are small, and must not move the cache away from the main view
    if(width * height * 2 < screen.width * screen.height || width > TileCache::MAX_VIEW_W || height > TileCache::MAX_VIEW_H)
    {
        terr::draw(ctx, screen.px, screen.stride, clip, -screen.ox, -screen.oy);
        return;
    }
    ++terr::stats.frames;
    uint32_t from = nowUs();
    TileCache::Runs runs;
    const unsigned numRuns = m.cache.plan(clip, -screen.ox, -screen.oy, runs);
    for(unsigned i = 0; i < numRuns; ++i)
    {
        m.cache.refresh(ctx, runs[i]);
        terr::stats.blocks += runs[i].n;
    }
    terr::stats.refreshUs += nowUs() - from;

    // The objects of the map are drawn from the top down, so they can follow the copy. rd2d waits where they catch up
    const bool whole = width == screen.width && height == screen.height;
    if(whole && dmaStart(m.cache.job(screen.px, screen.stride, clip), m.cache.dirtyRows()))
    {
        rd_open(dmaWait);
        if(!rd_can_open || copyMode != CopyMode::Overlap)
            rd_need(RD_ALL);
        return;
    }
    from = nowUs();
    m.cache.copy(screen.px, screen.stride, clip, clip.y0, clip.y1);
    terr::stats.cpuUs += nowUs() - from;
}
