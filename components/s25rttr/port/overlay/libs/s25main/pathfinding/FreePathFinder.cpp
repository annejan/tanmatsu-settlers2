// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: findPathAlternatingConditions finds the same routes with less work, and its nodes take
// 8 bytes in place of 36.

#include "pathfinding/FreePathFinder.h"
#include "EventManager.h"
#include "RttrForeachPt.h"
#include "pathfinding/NewNode.h"
#include "world/GameWorldBase.h"
#include "s25util/Log.h"

//////////////////////////////////////////////////////////////////////////
/// FreePathFinder implementation
//////////////////////////////////////////////////////////////////////////

/// MapNodes
using MapNodes = std::vector<NewNode>;
using FreePathNodes = std::vector<FreePathNode>;
MapNodes nodes;
FreePathNodes fpNodes;

void FreePathFinder::init(const MapExtent& mapSize)
{
    currentVisit = 0;
    size_ = Extent(mapSize);
    // Reset nodes
    nodes.clear();
    fpNodes.clear();
    nodes.resize(size_.x * size_.y);
    fpNodes.resize(nodes.size());
    RTTR_FOREACH_PT(MapPoint, size_)
    {
        const unsigned idx = gwb_.getIdx(pt);
        fpNodes[idx].lastVisited = 0;
        fpNodes[idx].mapPt = pt;
    }
}

void FreePathFinder::increaseCurrentVisit()
{
    // if the counter reaches its maxium, tidy up
    if(currentVisit == std::numeric_limits<unsigned>::max())
    {
        for(auto& node : nodes)
        {
            node.lastVisited = 0;
        }
        for(auto& fpNode : fpNodes)
        {
            fpNode.lastVisited = 0;
        }
        currentVisit = 1;
    } else
        currentVisit++;
}

namespace {
// Bits of NewNode::state. "Odd" and "even" is the number of steps from the start.
constexpr uint8_t REACHED_ODD = 1;
constexpr uint8_t REACHED_EVEN = 2;
constexpr uint8_t ODD_CHECKED = 4;
constexpr uint8_t ODD_OK = 8;
constexpr uint8_t EVEN_CHECKED = 16;
constexpr uint8_t EVEN_OK = 32;

// Kept between the calls for their memory
std::vector<MapPoint> curLayer, nextLayer, evenPtsOnRoute;
} // namespace

/// Breadth-first search over the free terrain for a road with possible flags at every 2nd point: a point is reached
/// after an odd number of steps (IsNodeOK) and after an even one (IsNodeOKAlternate), and is a node for each
bool FreePathFinder::findPathAlternatingConditions(const MapPoint start, const MapPoint dest, const bool randomRoute,
                                                   const unsigned maxLength, std::vector<Direction>* route,
                                                   unsigned* length, Direction* firstDir, FP_Node_OK_Callback IsNodeOK,
                                                   FP_Node_OK_Callback IsNodeOKAlternate,
                                                   FP_Node_OK_Callback IsNodeToDestOk, const void* param)
{
    if(start == dest)
    {
        // Path where start==goal should never happen
        RTTR_Assert(false);
        LOG.write("WARNING: Bug detected (GF: %u). Please report this with the savegame and replay (Start==Dest in "
                  "pathfinding %u,%u)\n")
          % gwb_.getEvMgr().getCurrentGF() % unsigned(start.x) % unsigned(start.y);
        // But for now we assume it to be valid and return (kind of) correct values
        if(route)
            route->clear();
        if(length)
            *length = 0;
        if(firstDir)
            *firstDir = Direction::East;
        return true;
    }

    // increase currentVisit, so we don't have to clear the visited-states at every run
    increaseCurrentVisit();

    const auto getNode = [this](const MapPoint pt) -> NewNode& {
        NewNode& node = nodes[gwb_.getIdx(pt)];
        if(node.lastVisited != currentVisit)
        {
            node.lastVisited = currentVisit;
            node.state = 0;
        }
        return node;
    };

    curLayer.assign(1, start);
    getNode(start).state = REACHED_EVEN;

    // Start at random dir (so different jobs may use different roads)
    const Direction startDir =
      randomRoute ? convertToDirection(gwb_.getIdx(start) * gwb_.getEvMgr().getCurrentGF()) : Direction::West;

    // All points of a layer are "way" steps from the start
    for(unsigned way = 0; way < maxLength && !curLayer.empty(); ++way, curLayer.swap(nextLayer))
    {
        const bool toEven = (way & 1u) != 0;
        const auto isNodeOk = toEven ? IsNodeOKAlternate : IsNodeOK;
        const uint8_t reachedBit = toEven ? REACHED_EVEN : REACHED_ODD;
        const uint8_t checkedBit = toEven ? EVEN_CHECKED : ODD_CHECKED;
        const uint8_t okBit = toEven ? EVEN_OK : ODD_OK;
        nextLayer.clear();

        for(const MapPoint curPt : curLayer)
        {
            bool isRouteKnown = false;
            for(const auto dir : helpers::enumRange(startDir))
            {
                const MapPoint nbPt = gwb_.getNeighbour(curPt, dir);
                NewNode& nb = getNode(nbPt);
                if(nb.state & reachedBit)
                    continue;

                if(nbPt != dest)
                {
                    // Too far away to get there with the steps that are left. The same is then true for every point
                    // that would only be reached over this one, so this does not change the route
                    if(way + 1u + gwb_.calcDistance(nbPt, dest) > maxLength)
                        continue;

                    if(isNodeOk)
                    {
                        if(!(nb.state & checkedBit))
                        {
                            nb.state |= checkedBit;
                            // A flag can't be next to the start and the end
                            if((!toEven || (gwb_.calcDistance(nbPt, start) >= 2 && gwb_.calcDistance(nbPt, dest) >= 2))
                               && isNodeOk(gwb_, nbPt, dir, param))
                                nb.state |= okBit;
                        }
                        if(!(nb.state & okBit))
                            continue;
                        if(toEven)
                        {
                            if(!isRouteKnown)
                            {
                                // Points with an even number of steps on the route to the current point
                                isRouteKnown = true;
                                evenPtsOnRoute.clear();
                                MapPoint pt = curPt;
                                for(unsigned i = way - 1u; i > 1; --i)
                                {
                                    const NewNode& node = nodes[gwb_.getIdx(pt)];
                                    pt = gwb_.getNeighbour(pt, ((i & 1u) ? node.dirEven : node.dir) + 3u);
                                    if(!(i & 1u))
                                        evenPtsOnRoute.push_back(pt);
                                }
                            }
                            bool tooClose = false;
                            for(const MapPoint pt : evenPtsOnRoute)
                            {
                                const int dy = std::abs(pt.y - nbPt.y);
                                if((dy <= 1 || dy + 1 == size_.y) && gwb_.calcDistance(nbPt, pt) < 2)
                                {
                                    tooClose = true;
                                    break;
                                }
                            }
                            if(tooClose)
                                continue;
                        }
                    }
                }

                // Conditions for all nodes
                if(IsNodeToDestOk && !IsNodeToDestOk(gwb_, nbPt, dir, param))
                    continue;

                nb.state |= reachedBit;
                (toEven ? nb.dirEven : nb.dir) = dir;
                if(nbPt != dest)
                {
                    nextLayer.push_back(nbPt);
                    continue;
                }

                const unsigned routeLen = way + 1u;
                if(length)
                    *length = routeLen;
                if(route)
                    route->resize(routeLen);
                MapPoint pt = dest;
                for(unsigned i = routeLen; i > 0; --i)
                {
                    const NewNode& node = nodes[gwb_.getIdx(pt)];
                    const Direction stepDir = (i & 1u) ? node.dir : node.dirEven;
                    if(route)
                        (*route)[i - 1u] = stepDir;
                    if(firstDir && i == 1u)
                        *firstDir = stepDir;
                    pt = gwb_.getNeighbour(pt, stepDir + 3u);
                }
                return true;
            }
        }
    }

    return false;
}

std::vector<bool> FreePathFinder::findPossibleDests(const MapPoint start, const unsigned maxLength,
                                                    FP_Node_OK_Callback IsNodeOK, FP_Node_OK_Callback IsNodeOKAlternate,
                                                    const void* param)
{
    increaseCurrentVisit();
    std::vector<bool> possibleDests(nodes.size());
    curLayer.assign(1, start);
    for(unsigned way = 0; way < maxLength && !curLayer.empty(); ++way, curLayer.swap(nextLayer))
    {
        const bool toEven = (way & 1u) != 0;
        const auto isNodeOk = toEven ? IsNodeOKAlternate : IsNodeOK;
        const uint8_t checkedBit = toEven ? EVEN_CHECKED : ODD_CHECKED;
        nextLayer.clear();
        for(const MapPoint curPt : curLayer)
        {
            for(const auto dir : helpers::EnumRange<Direction>{})
            {
                const MapPoint nbPt = gwb_.getNeighbour(curPt, dir);
                const unsigned nbIdx = gwb_.getIdx(nbPt);
                possibleDests[nbIdx] = true;
                NewNode& nb = nodes[nbIdx];
                if(nb.lastVisited != currentVisit)
                {
                    nb.lastVisited = currentVisit;
                    nb.state = 0;
                }
                if(nb.state & checkedBit)
                    continue;
                nb.state |= checkedBit;
                if((!toEven || gwb_.calcDistance(nbPt, start) >= 2) && isNodeOk(gwb_, nbPt, dir, param))
                    nextLayer.push_back(nbPt);
            }
        }
    }
    return possibleDests;
}
