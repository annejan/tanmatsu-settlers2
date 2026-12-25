// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// For the tests on the PC only: as much of ESP-IDF as they need.
#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define heap_caps_aligned_alloc(align, size, caps) aligned_alloc(align, size)
#define heap_caps_free free
