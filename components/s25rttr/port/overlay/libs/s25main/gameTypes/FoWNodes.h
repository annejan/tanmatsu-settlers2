// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "RTTR_Assert.h"
#include "gameTypes/FoWNode.h"
#include "gameData/MaxPlayers.h"
#include <cstdint>

/// How the players see a point of the map: in place of an array with a FoWNode for each of MAX_PLAYERS players. The nodes
/// are in a pool of the World, which has only the players that take part. For the others a point is always invisible.
class FoWNodes
{
    static_assert(MAX_PLAYERS <= 8, "One bit for each player");

    FoWNode* nodes_ = nullptr;
    uint8_t players_ = 0;

    static constexpr unsigned count(unsigned bits)
    {
        bits = (bits & 0x55) + ((bits >> 1) & 0x55);
        bits = (bits & 0x33) + ((bits >> 2) & 0x33);
        return (bits & 0x0F) + (bits >> 4);
    }
    bool has(unsigned player) const { return (players_ >> player) & 1u; }
    FoWNode& get(unsigned player) const { return nodes_[count(players_ & ((1u << player) - 1u))]; }

public:
    FoWNodes() = default;
    /// nodes: one for each bit in players
    FoWNodes(FoWNode* nodes, uint8_t players) : nodes_(nodes), players_(players) {}

    static constexpr unsigned size() { return MAX_PLAYERS; }
    static constexpr unsigned getNumNodes(uint8_t players) { return count(players); }

    const FoWNode& operator[](unsigned player) const
    {
        RTTR_Assert(player < MAX_PLAYERS);
        static const FoWNode invisible;
        return has(player) ? get(player) : invisible;
    }
    FoWNode& operator[](unsigned player)
    {
        RTTR_Assert(player < MAX_PLAYERS);
        if(has(player))
            return get(player);
        // Takes what a savegame has for this player, and is forgotten
        static FoWNode ignored;
        ignored = FoWNode();
        return ignored;
    }

    /// Only the players that take part
    FoWNode* begin() const { return nodes_; }
    FoWNode* end() const { return nodes_ + count(players_); }
};
