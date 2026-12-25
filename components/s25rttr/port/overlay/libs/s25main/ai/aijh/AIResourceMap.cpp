// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: the same values with less work and memory. The sums over a radius come from running
// sums over the rows.

#include "AIResourceMap.h"
#include "RttrForeachPt.h"
#include "ai/AIInterface.h"
#include "ai/aijh/AIMap.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobUsual.h"
#include "gameData/TerrainDesc.h"
#include <cstdlib>
#include <limits>

namespace AIJH {

static constexpr bool isDiminishable(AIResource res)
{
    switch(res)
    {
        case AIResource::Gold:
        case AIResource::Ironore:
        case AIResource::Coal:
        case AIResource::Granite:
        case AIResource::Fish:
        case AIResource::Stones: return true;
        case AIResource::Wood:
        case AIResource::Plantspace:
        case AIResource::Borderland: return false;
    }
    return false;
}

namespace {
/// Sums of the ratings of all points in a radius (AIInterface::calcResourceValue) for points around a center.
/// It holds a running sum for each row of the hexagon around the center.
class RatingSums
{
public:
    /// The sums are for points up to "reach" away from the center
    RatingSums(const AIInterface& aii, const AIResource res, const MapPoint center, const int reach)
        : radius(RES_RADIUS[res]), size(reach + radius), stride(2 * size + 2)
    {
        const MapExtent mapSize = aii.gwb.getSize();
        sums.resize(stride * (2 * size + 1));
        int* row = sums.data();
        for(int dy = -size; dy <= size; ++dy, row += stride)
        {
            const int y = (center.y + dy + size * mapSize.y) % mapSize.y;
            // Count in half points: an odd row is half a point to the right
            const int x = (2 * center.x + (center.y & 1) - halfWidth(size, dy) - (y & 1)) / 2;
            MapPoint pt((x + size * mapSize.x) % mapSize.x, y);
            row[0] = 0;
            for(int i = 0; i <= halfWidth(size, dy); ++i)
            {
                row[i + 1] = row[i] + aii.getResourceRating(pt, res);
                if(++pt.x == mapSize.x)
                    pt.x = 0;
            }
        }
    }

    /// Sum for the point at (dx, dy) from the center, dx in half points
    int get(const int dx, const int dy) const
    {
        int sum = 0;
        const int* row = &sums[(dy - radius + size) * stride];
        for(int ry = -radius; ry <= radius; ++ry, row += stride)
        {
            const int first = (dx - halfWidth(radius, ry) + halfWidth(size, dy + ry)) / 2;
            sum += row[first + halfWidth(radius, ry) + 1] - row[first];
        }
        return sum;
    }

private:
    /// Half points from the middle of the row to its end
    static int halfWidth(const int r, const int dy) { return 2 * r - std::abs(dy); }

    const int radius, size, stride;
    static std::vector<int> sums; // Kept for its memory
};
std::vector<int> RatingSums::sums;

/// Way in half points in x-direction and in y-direction for a step
constexpr helpers::EnumArray<int, Direction> STEP_X = {-2, -1, 1, 2, 1, -1};
constexpr helpers::EnumArray<int, Direction> STEP_Y = {0, -1, -1, 0, 1, 1};
} // namespace

AIResourceMap::AIResourceMap(const AIResource res, bool isInfinite, const AIInterface& aii, const AIMap& aiMap)
    : res(res), isInfinite(isInfinite), isDiminishableResource(isDiminishable(res)), resRadius(RES_RADIUS[res]),
      aii(aii), aiMap(aiMap)
{}

AIResourceMap::~AIResourceMap() = default;

void AIResourceMap::init()
{
    const MapExtent mapSize = aiMap.getSize();

    map.resize(mapSize);
    values.assign(prodOfComponents(mapSize), 0);
    largeValues.clear();
    // Calculate value for each point.
    // This is quite expensive so do just for the diminishable resources to sort out ones where there will never be
    // anything, which allows to skip calculating the value when updating the resource map
    if(isDiminishableResource)
    {
        ETerrain requiredTerrain;
        if(res == AIResource::Fish || res == AIResource::Stones)
            requiredTerrain = ETerrain::Buildable;
        else
        {
            RTTR_Assert(helpers::contains(
              std::vector<AIResource>{AIResource::Gold, AIResource::Ironore, AIResource::Coal, AIResource::Granite},
              res));
            requiredTerrain = ETerrain::Mineable;
        }
        const int radius = resRadius;
        const int width = mapSize.x, height = mapSize.y;

        // Running sum over each row, which goes on over the border for one radius on both sides
        const int stride = width + 2 * radius + 1;
        std::vector<int> sums(stride * height);
        bool hasAny = false;
        for(int y = 0; y < height; ++y)
        {
            int* row = &sums[y * stride];
            for(int x = -radius; x < width + radius; ++x, ++row)
            {
                const int rating = aii.getResourceRating(MapPoint((x + radius * width) % width, y), res);
                hasAny |= rating != 0;
                row[1] = row[0] + rating;
            }
        }
        if(!hasAny)
            return;

        RTTR_FOREACH_PT(MapPoint, mapSize)
        {
            // Calculate only if we can build there
            if(!aii.gwb.isOfTerrain(pt, [requiredTerrain](const TerrainDesc& desc) { return desc.is(requiredTerrain); }))
                continue;
            int sum = 0;
            for(int dy = -radius; dy <= radius; ++dy)
            {
                const int y = (pt.y + dy + radius * height) % height;
                // First point in the row, counted in half points: an odd row is half a point to the right
                const int first = (2 * (pt.x + radius) + (pt.y & 1) - (2 * radius - std::abs(dy)) - (y & 1)) / 2;
                const int* row = &sums[y * stride + first];
                sum += row[2 * radius + 1 - std::abs(dy)] - row[0];
            }
            set(map.getIdx(pt), sum);
        }
    }
}

void AIResourceMap::set(const unsigned idx, const int value)
{
    if(value > TOO_LARGE && value <= std::numeric_limits<int16_t>::max())
    {
        if(values[idx] == TOO_LARGE)
            largeValues.erase(idx);
        values[idx] = static_cast<int16_t>(value);
    } else
    {
        values[idx] = TOO_LARGE;
        largeValues[idx] = value;
    }
}

void AIResourceMap::updateAround(const MapPoint& pt, int radius)
{
    if(isDiminishableResource)
        updateAroundDiminishable(pt, radius);
    else
        updateAroundReplinishable(pt, radius);
}

MapPoint AIResourceMap::findBestPosition(const MapPoint& pt, BuildingQuality size, unsigned radius, int minimum) const
{
    MapPoint best = MapPoint::invalid();
    int bestValue = (minimum == std::numeric_limits<int>::min()) ? minimum : minimum - 1;

    std::vector<MapPoint> pts = aii.gwb.getPointsInRadiusWithCenter(pt, radius);
    for(const MapPoint& curPt : pts)
    {
        const unsigned idx = map.getIdx(curPt);
        if(get(idx) > bestValue)
        {
            if(!aiMap[idx].reachable || !aiMap[idx].owned || aiMap[idx].farmed)
                continue;
            RTTR_Assert(aii.getBuildingQuality(curPt)
                        == aiMap[curPt].bq); // Temporary, to check if aiMap is correctly update, see below
            if(!canUseBq(aii.getBuildingQuality(curPt), size)) // map[idx].bq; TODO: Update nodes BQ and use that
                continue;
            // special case fish -> check for other fishery buildings
            if(res == AIResource::Fish && aii.isBuildingNearby(BuildingType::Fishery, curPt, 5))
                continue;
            if(res == AIResource::Borderland
               && (aii.gwb.isOnRoad(aii.gwb.getNeighbour(curPt, Direction::SouthEast))
                   || aii.gwb.isInsideComputerBarrier(curPt)))
                continue;
            // dont build next to empty harborspots
            if(aii.isHarborPosClose(curPt, 2, true))
                continue;
            best = curPt;
            bestValue = get(idx);
            // TODO: calculate "perfect" rating and instantly return if we got that already
        }
    }

    return best;
}

void AIResourceMap::avoidPosition(const MapPoint& pt)
{
    set(map.getIdx(pt), 0);
}

void AIResourceMap::updateAroundDiminishable(const MapPoint& pt, const int radius)
{
    if(isInfinite)
        return;

    // Most areas have nothing (left)
    if(!map.checkPointsInRadius(
         pt, radius, [this](const MapPoint curPt, unsigned) { return values[map.getIdx(curPt)] != 0; }, false))
        return;

    const RatingSums sums(aii, res, pt, radius);

    // Upstream calculates a value from the one of the last point by the points which are only in one of both ranges.
    // But it starts with the old value of the current point in place of the new value of the last one, so that the values
    // drift. The decisions depend on them: do the same.
    bool lastCircleValueCalculated = false;
    bool lastValueCalculated = false;
    // to avoid having to calculate a value twice and still move left on the same level without any problems we use this
    // variable to remember the first calculation we did in the circle.
    int circleStartValue = 0;

    MapPoint curPt = pt;
    for(int r = 1; r <= radius; ++r)
    {
        curPt = map.getNeighbour(curPt, Direction::West);
        int dx = -2 * r, dy = 0;
        for(const auto curDir : helpers::enumRange(Direction::NorthEast))
        {
            for(int step = 0; step < r; ++step, curPt = map.getNeighbour(curPt, curDir))
            {
                const auto change = [&](const Direction dir) {
                    return sums.get(dx, dy) - sums.get(dx - STEP_X[dir], dy - STEP_Y[dir]);
                };
                const bool isCircleStart = step == 0 && curDir == Direction::NorthEast;

                const unsigned idx = map.getIdx(curPt);
                int resMapVal = get(idx);
                if(!resMapVal) // was there ever anything? if not skip it!
                {
                    if(isCircleStart)
                        lastCircleValueCalculated = false;
                    lastValueCalculated = false;
                } else if(isCircleStart)
                {
                    // only do a complete calculation for the first point or when moving outward and the last value is
                    // unknown
                    if(r == 1 || !lastCircleValueCalculated)
                    {
                        resMapVal = sums.get(dx, dy);
                        lastCircleValueCalculated = true;
                        lastValueCalculated = true;
                    } else // circle not yet started? -> last direction was outward (left=0)
                        resMapVal = circleStartValue + change(Direction::West);
                    circleStartValue = resMapVal;
                } else if(lastValueCalculated)
                    resMapVal += change(step > 0 ? curDir : curDir - 1u);
                else
                {
                    resMapVal = sums.get(dx, dy);
                    lastValueCalculated = true;
                }
                set(idx, resMapVal);
                dx += STEP_X[curDir];
                dy += STEP_Y[curDir];
            }
        }
    }
}

void AIResourceMap::updateAroundReplinishable(const MapPoint& pt, const int radius)
{
    const RatingSums sums(aii, res, pt, radius);

    MapPoint curPt = pt;
    for(int r = 1; r <= radius; ++r)
    {
        curPt = map.getNeighbour(curPt, Direction::West);
        int dx = -2 * r, dy = 0;
        for(const auto curDir : helpers::enumRange(Direction::NorthEast))
        {
            for(int step = 0; step < r; ++step, curPt = map.getNeighbour(curPt, curDir))
            {
                set(map.getIdx(curPt), sums.get(dx, dy));
                dx += STEP_X[curDir];
                dy += STEP_Y[curDir];
            }
        }
    }
}

} // namespace AIJH
