// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: the same public interface, but it draws in
// software (port/terrain) into rd_screen and keeps 5 bytes a node, not 336.

#pragma once

#include "Point.h"
#include "terr_core.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"
#include "gameData/MapConsts.h"
#include <boost/noncopyable.hpp>
#include <memory>
#include <vector>

class GameWorldViewer;

/// Draws the terrain with its roads, at zoom 1
class TerrainRenderer : private boost::noncopyable
{
public:
    TerrainRenderer();
    ~TerrainRenderer();

    /// Prepares the data for a map. Upstream's name; there is no OpenGL
    void generateOpenGL(const GameWorldViewer& gwv);

    /// Draws the map between the given points. Optionally returns percentage of water drawn
    void draw(const Position& firstPt, const Position& lastPt, const GameWorldViewer& gwv, unsigned* water) const;

    /// Converts given point into a MapPoint (0 <= x < width and 0 <= y < height)
    /// Optionally returns offset of returned point to original point in pixels (for drawing)
    MapPoint convertCoords(Position pt, Position* offset = nullptr) const;
    /// Get position of node in pixels (VertexPos)
    PointF getVertexPos(const MapPoint pt) const
    {
        return PointF(float(pt.x * TR_W + (pt.y & 1) * (TR_W / 2)),
                      float(pt.y * TR_H - nodes_[getIdx(pt)].alt * HEIGHT_FACTOR));
    }
    /// Get neighbour position of a node (VertexPos) potentially shifted so that the returned value is next to
    /// getNodePos(pt)
    PointF getNeighbourVertexPos(MapPoint pt, Direction dir) const;

    /// Callback function for altitude changes
    void altitudeChanged(MapPoint pt, const GameWorldViewer& gwv);
    /// Callback function for visibility changes
    void visibilityChanged(MapPoint pt, const GameWorldViewer& gwv);

    /// Recalculates all colors on the map
    void updateAllColors(const GameWorldViewer& gwv);

private:
    struct Impl;

    MapExtent size_;
    std::vector<terr::Node> nodes_;
    std::unique_ptr<Impl> impl_;

    unsigned getIdx(const MapPoint pt) const { return unsigned(pt.y) * size_.x + pt.x; }
    /// Returns whether it changed
    bool updateLight(MapPoint pt, const GameWorldViewer& gwv);
    /// The pixels that depend on this node need to be drawn again
    void nodeChanged(MapPoint pt) const;
};
