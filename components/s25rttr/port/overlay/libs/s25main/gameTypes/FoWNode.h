// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: what a player saw is only kept for points that are in the fog now, which are the only
// ones where it is used. There is a FoWNode for each player and point of the map.

#pragma once

#include "Direction.h"
#include "FoWObject.h"
#include "helpers/EnumArray.h"
#include "gameTypes/MapTypes.h"
#include <cstdint>
#include <memory>
#include <stdexcept>

class SerializedGameData;

enum class BorderStonePos
{
    OnPoint,
    HalfEast,
    HalfSouthEast,
    HalfSouthWest
};

constexpr auto maxEnumValue(BorderStonePos)
{
    return BorderStonePos::HalfSouthWest;
}

inline Direction toDirection(BorderStonePos dir)
{
    switch(dir)
    {
        case BorderStonePos::HalfEast: return Direction::East;
        case BorderStonePos::HalfSouthEast: return Direction::SouthEast;
        case BorderStonePos::HalfSouthWest: return Direction::SouthWest;
        case BorderStonePos::OnPoint: break;
    }
    throw std::logic_error("Can't convert");
}

/// Border stones on 1 node: Directly on Point and halfway to E, SE and SW
using BoundaryStones = helpers::EnumArray<uint8_t, BorderStonePos>;

/// What a player saw when the point was visible the last time
struct FoWView
{
    /// Zeit (GF-Zeitpunkt), zu der, der Punkt zuletzt aktualisiert wurde
    unsigned last_update_time;
    /// FOW-Objekt
    std::unique_ptr<FOWObject> object;
    helpers::EnumArray<PointRoad, RoadDir> roads;
    unsigned char owner;
    BoundaryStones boundary_stones;

    FoWView();
};

/// How a player sees the point in FoW
struct FoWNode
{
    /// Sichtbarkeit des Punktes
    Visibility visibility;

    FoWNode();
    void serialize(SerializedGameData& sgd) const;
    void deserialize(SerializedGameData& sgd);

    /// The view if there is one, or an empty one
    const FoWView& getView() const;
    /// Forget the old view and return a new, empty one
    FoWView& resetView();
    void removeView() { view_.reset(); }

private:
    std::unique_ptr<FoWView> view_;
};
