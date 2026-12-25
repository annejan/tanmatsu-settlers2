# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""The computer player, with the same decisions for less work and memory. One step of it could take a second on the
badge, and it does not run beside the picture.

Checked with whole games against upstream (every checksum, command and resource map). The rest is in the overlay:
ai/aijh/AIResourceMap.* and pathfinding/{FreePathFinder.cpp,NewNode.h}."""

AI = "libs/s25main/ai/"

EDITS = [
    # A node of the AI's map takes 7 bytes in place of 16
    (AI + "AIResource.h", "enum class AINodeResource\n", "enum class AINodeResource : uint8_t\n"),
    (AI + "AIResource.h", '#include "gameTypes/Resource.h"\n', '#include "gameTypes/Resource.h"\n#include <cstdint>\n'),

    # A search for a road stops at the length that is still of use
    (AI + "AIInterface.cpp",
     "                                         unsigned* length /*= nullptr*/) const\n",
     "                                         unsigned* length /*= nullptr*/, unsigned maxLength /*= 100*/) const\n"),
    (AI + "AIInterface.cpp",
     "findPathAlternatingConditions(start, target, false, 100, route, length, nullptr,\n",
     "findPathAlternatingConditions(start, target, false, maxLength, route, length,\n"
     "                                                                 nullptr,\n"),

    # connectFlagToRoadSytem: the cheap tests first, and no search for a road that can't be better than the best one
    (AI + "aijh/AIConstruction.cpp",
     """        // Gibts überhaupt einen Pfad zu dieser Flagge
        if(!aii.findFreePathForNewRoad(flag->getPos(), curFlag->getPos(), &tmpRoute, &length))
            continue;

        // Wenn ja""",
     """        // A road is never shorter than this
        const unsigned minLength = aii.gwb.calcDistance(flag->getPos(), curFlag->getPos());
        if(2 * minLength >= shortestLength)
            continue;

        // Find path from current flag to target. If the current flag IS the target then we have already a path with
        // distance=0
        unsigned distance = 0;
        bool pathFound = curFlag == targetFlag || aii.findPathOnRoads(*curFlag, *targetFlag, &distance);

        // Gewählte Fahne hat leider auch kein Anschluß an ein Lager, zu schade!
        if(!pathFound || 2 * minLength + distance >= shortestLength)
            continue;

        // Sind wir mit der Fahne schon verbunden? Einmal reicht!
        // From the new flag: it has few roads or none, so that the search ends soon
        if(aii.findPathOnRoads(*flag, *curFlag))
            continue;

        // Gibts überhaupt einen Pfad zu dieser Flagge
        const unsigned maxLength = std::min(100u, (shortestLength - distance - 1) / 2);
        if(!possibleTargets.empty() && !possibleTargets[aii.gwb.getIdx(curFlag->getPos())])
            continue;
        if(!aii.findFreePathForNewRoad(flag->getPos(), curFlag->getPos(), &tmpRoute, &length, maxLength))
        {
            // One more search tells for all the others
            if(maxLength == 100 && possibleTargets.empty())
                possibleTargets = aii.findPossibleRoadTargets(flag->getPos());
            continue;
        }

        // Wenn ja"""),
    (AI + "aijh/AIConstruction.cpp",
     """        // Find path from current flag to target. If the current flag IS the target then we have already a path with
        // distance=0
        unsigned distance = 0;
        bool pathFound = curFlag == targetFlag || aii.findPathOnRoads(*curFlag, *targetFlag, &distance);

        // Gewählte Fahne hat leider auch kein Anschluß an ein Lager, zu schade!
        if(!pathFound)
            continue;

        // Sind wir mit der Fahne schon verbunden? Einmal reicht!
        if(aii.findPathOnRoads(*curFlag, *flag))
            continue;

""", ""),

    (AI + "aijh/AIConstruction.cpp", "    unsigned shortestLength = 99999;\n",
     "    unsigned shortestLength = 99999;\n    std::vector<bool> possibleTargets;\n"),

    # buildAlternativeRoad: the same
    (AI + "aijh/AIConstruction.cpp",
     """        if(!isConnectedToRoadSystem(&curFlag))
            continue;

        // Gibts überhaupt einen Pfad zu dieser Flagge
        if(!aii.findFreePathForNewRoad(flag->getPos(), curFlag.getPos(), &route, &newLength))
            continue;

        // Wenn ja, dann gucken ob""",
     """        if(!isConnectedToRoadSystem(&curFlag))
            continue;

        // gucken ob"""),
    (AI + "aijh/AIConstruction.cpp",
     """                oldLength += mainroad.size();
        }
""",
     """                oldLength += mainroad.size();
        }

        // Gibts überhaupt einen Pfad zu dieser Flagge
        unsigned maxLength = 100;
        if(pathAvailable)
        {
            maxLength = oldLength ? std::min(maxLength, (oldLength - 1) / lengthFactor) : 0;
            if(aii.gwb.calcDistance(flag->getPos(), curFlag.getPos()) > maxLength)
                continue;
        }
        if(!aii.findFreePathForNewRoad(flag->getPos(), curFlag.getPos(), &route, &newLength, maxLength))
            continue;

"""),

    # The harbors that count are few, often none
    (AI + "AIInterface.cpp",
     """    for(const auto id : helpers::idRange<HarborId>(gwb.getNumHarborPoints()))
    {
        const MapPoint harborPoint = gwb.getHarborPoint(id);
        if(gwb.calcDistance(pt, harborPoint) <= maxDistance && helpers::contains(usableHarbors_, id))
""",
     """    for(const auto id : usableHarbors_)
    {
        const MapPoint harborPoint = gwb.getHarborPoint(id);
        if(gwb.calcDistance(pt, harborPoint) <= maxDistance)
"""),

    # When there is no road to one flag there is often none to the others, and each search goes over all of the territory
    ("libs/s25main/pathfinding/FreePathFinder.h",
     "                                       FP_Node_OK_Callback IsNodeToDestOk, const void* param);\n",
     "                                       FP_Node_OK_Callback IsNodeToDestOk, const void* param);\n\n"
     "    /// For each point (by its index) false if findPathAlternatingConditions finds no path to it from start. It ignores\n"
     "    /// that possible flags on a path may be too close to each other, so that there can be no path if it is true.\n"
     "    std::vector<bool> findPossibleDests(MapPoint start, unsigned maxLength, FP_Node_OK_Callback IsNodeOK,\n"
     "                                        FP_Node_OK_Callback IsNodeOKAlternate, const void* param);\n"),
    (AI + "AIInterface.h",
     "                                unsigned* length = nullptr) const;\n",
     "                                unsigned* length = nullptr, unsigned maxLength = 100) const;\n"
     "    /// For each point (by its index) false if findFreePathForNewRoad finds no path to it from start\n"
     "    std::vector<bool> findPossibleRoadTargets(MapPoint start) const;\n"),
    (AI + "AIInterface.cpp",
     "bool AIInterface::calcBQSumDifference(",
     "std::vector<bool> AIInterface::findPossibleRoadTargets(const MapPoint start) const\n"
     "{\n"
     "    const Param_RoadPath param{false};\n"
     "    return gwb.getFreePathFinder().findPossibleDests(start, 100, isPointOKRoadPath, isPointOKRoadPathEvenStep, &param);\n"
     "}\n\n"
     "bool AIInterface::calcBQSumDifference("),
]
