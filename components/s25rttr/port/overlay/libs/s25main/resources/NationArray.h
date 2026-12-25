// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "helpers/EnumArray.h"
#include "gameTypes/Nation.h"
#include <memory>

/// Array over the nations with elements that are made on their first use: a game has only some of the nations.
template<typename T>
class NationArray
{
    helpers::EnumArray<std::unique_ptr<T>, Nation> elements_;

public:
    T& operator[](Nation nation)
    {
        auto& element = elements_[nation];
        if(!element)
            element = std::make_unique<T>();
        return *element;
    }
    void clear()
    {
        for(auto& element : elements_)
            element.reset();
    }
};
