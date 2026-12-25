// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: small nodes. There is one of each for each point of the map.

#pragma once

#include "pathfinding/OpenListBinaryHeap.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>

/// Class for a node used by FreePathFinder::findPathAlternatingConditions
struct NewNode
{
    /// The other members belong to the search with this number
    unsigned lastVisited = 0;
    /// Bits: how the node was reached, and results of the callbacks
    uint8_t state = 0;
    /// Direction by which the node was reached after an odd and an even number of steps
    Direction dir = Direction::West;
    Direction dirEven = Direction::West;
};

struct FreePathNode : BinaryHeapPosMarker
{
    /// Indicator if node was visited (lastVisited == currentVisit)
    unsigned lastVisited;
    /// Previous node
    FreePathNode* prev;
    /// Distance from start to this node
    uint16_t curDistance;
    /// Distance from node to target
    uint16_t targetDistance;
    /// Distance from start over thise node to target (== curDistance + targetDistance)
    uint16_t estimatedDistance;
    /// Point on map which this node represents
    MapPoint mapPt;
    /// Direction used to reach this node
    Direction dir;
};
