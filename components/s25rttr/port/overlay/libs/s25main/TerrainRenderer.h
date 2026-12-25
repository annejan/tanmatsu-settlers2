// Software replacement for upstream's TerrainRenderer.h: the same public interface, 5 bytes a map node.
#pragma once
#include "Point.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"
#include "gameData/MapConsts.h"
#include "terr_core.h"
#include <boost/noncopyable.hpp>
#include <memory>
#include <vector>

class GameWorldViewer;

class TerrainRenderer : private boost::noncopyable
{
public:
    TerrainRenderer();
    ~TerrainRenderer();
    void init(const MapExtent& size);
    void generateOpenGL(const GameWorldViewer& gwv);
    void draw(const Position& firstPt, const Position& lastPt, const GameWorldViewer& gwv, unsigned* water) const;
    MapPoint convertCoords(Position pt, Position* offset = nullptr) const;
    PointF getVertexPos(const MapPoint pt) const
    {
        return PointF(float(pt.x * TR_W + (pt.y & 1) * (TR_W / 2)), float(pt.y * TR_H - nodes[idx(pt)].alt * HEIGHT_FACTOR));
    }
    PointF getNeighbourVertexPos(MapPoint pt, Direction dir) const;
    void altitudeChanged(MapPoint pt, const GameWorldViewer& gwv);
    void visibilityChanged(MapPoint pt, const GameWorldViewer& gwv);
    void updateAllColors(const GameWorldViewer& gwv);

private:
    struct Impl;
    MapExtent size_;
    std::vector<terr::Node> nodes;      // altitude, light, two local terrain numbers
    std::vector<uint8_t> roads;         // 2 bits of PointRoad for E, SE, SW
    std::unique_ptr<Impl> impl;
    unsigned idx(const MapPoint pt) const { return unsigned(pt.y) * size_.x + pt.x; }
    void updateLight(MapPoint pt, const GameWorldViewer& gwv);
    void build(const GameWorldViewer& gwv);
};
