// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: the same values with less work and memory. The sums over a radius come from running
// sums over the rows.

#pragma once

#include "AIMap.h"
#include "ai/AIResource.h"
#include "world/MapBase.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include <cstdint>
#include <limits>
#include <map>
#include <vector>

class AIInterface;
namespace AIJH {

class AIResourceMap
{
public:
    AIResourceMap(AIResource res, bool isInfinite, const AIInterface& aii, const AIMap& aiMap);
    ~AIResourceMap();

    /// Initialize the resource map
    void init();

    void updateAround(const MapPoint& pt, int radius);

    /// Finds the best position for a specific resource in an area using the resource maps,
    /// satisfying the minimum value, returns false if no such position is found
    MapPoint findBestPosition(const MapPoint& pt, BuildingQuality size, unsigned radius, int minimum) const;

    /// Marks a position to be avoided.
    /// Only has an effect on diminishable resources where this blocks this point forever
    void avoidPosition(const MapPoint& pt);

    int operator[](const MapPoint& pt) const { return get(map.getIdx(pt)); }

private:
    int get(unsigned idx) const { return values[idx] != TOO_LARGE ? values[idx] : largeValues.at(idx); }
    void set(unsigned idx, int value);
    /// Update algorithm for resources which cannot be regrown
    void updateAroundDiminishable(const MapPoint& pt, int radius);
    /// Update algorithm for resources which can be replenished
    void updateAroundReplinishable(const MapPoint& pt, int radius);

    /// Which resource is stored in the map and radius of affected nodes
    const AIResource res;
    const bool isInfinite;
    const bool isDiminishableResource;
    const unsigned resRadius;

    /// The value of each point if it fits. The values of diminishable resources drift with each update without a known
    /// limit, so the few that do not fit are in largeValues
    static constexpr int16_t TOO_LARGE = std::numeric_limits<int16_t>::min();
    std::vector<int16_t> values;
    std::map<unsigned, int> largeValues;
    /// Size of the map
    MapBase map;
    const AIInterface& aii;
    const AIMap& aiMap;
};

} // namespace AIJH
