// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: see FoWNode.h

#include "gameTypes/FoWNode.h"
#include "SerializedGameData.h"
#include "enum_cast.hpp"
#include <algorithm>

FoWView::FoWView() : last_update_time(0), owner(0)
{
    std::fill(roads.begin(), roads.end(), PointRoad::None);
    std::fill(boundary_stones.begin(), boundary_stones.end(), 0);
}

FoWNode::FoWNode() : visibility(Visibility::Invisible) {}

const FoWView& FoWNode::getView() const
{
    static const FoWView empty;
    return view_ ? *view_ : empty;
}

FoWView& FoWNode::resetView()
{
    view_ = std::make_unique<FoWView>();
    return *view_;
}

void FoWNode::serialize(SerializedGameData& sgd) const
{
    sgd.pushEnum<uint8_t>(visibility);
    // Only in FoW can be FoW objects
    if(visibility == Visibility::FogOfWar)
    {
        const FoWView& view = getView();
        sgd.pushUnsignedInt(view.last_update_time);
        sgd.pushFOWObject(view.object.get());
        helpers::pushContainer(sgd, view.roads);
        sgd.pushUnsignedChar(view.owner);
        helpers::pushContainer(sgd, view.boundary_stones);
    }
}

void FoWNode::deserialize(SerializedGameData& sgd)
{
    visibility = sgd.pop<Visibility>();
    // Only in FoW can be FoW objects
    if(visibility == Visibility::FogOfWar)
    {
        FoWView& view = resetView();
        view.last_update_time = sgd.popUnsignedInt();
        view.object = sgd.popFOWObject();
        helpers::popContainer(sgd, view.roads);
        view.owner = sgd.popUnsignedChar();
        helpers::popContainer(sgd, view.boundary_stones);
    } else
        removeView();
}
