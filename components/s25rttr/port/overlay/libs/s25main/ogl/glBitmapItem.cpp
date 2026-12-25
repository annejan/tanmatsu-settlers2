// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Upstream's constructors are in glSmartBitmap::addLayer.
#include "glBitmapItem.h"

static_assert(sizeof(void*) != 4 || sizeof(glBitmapItem) == 12, "Thousands of these: keep them small");
