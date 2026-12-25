// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: the program stays in the classic locale. The
// badge's C++ library has no other, and std::locale("") may throw there.

#include "LocaleHelper.h"

const std::locale& LocaleHelper::getBfsDefaultLocale()
{
    return std::locale::classic();
}

bool LocaleHelper::init()
{
    return true;
}
