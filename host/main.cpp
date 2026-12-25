// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The PC program: the game itself is s2_engine_main(), as on the badge.
#include "s2_engine.h"
#include <cstdio>

int main()
{
    const int result = s2_engine_main();
    if(result)
        std::fprintf(stderr, "%s\n", s2_engine_error());
    return result;
}
