// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: the sprites are drawn from their own runs, so there is nothing to pack.

#pragma once

class glSmartBitmap;

class glTexturePacker
{
public:
    bool pack() { return true; }
    void add(glSmartBitmap&) {}
};
