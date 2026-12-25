// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A whole file into one block of memory. The SD card's driver moves data
// straight into a buffer that starts on a cache line (128 bytes); every other
// buffer, and stdio's, goes through 2 KB steps at a quarter of the speed.
#pragma once

#include <cstddef>
#include <cstdlib>
#include <memory>

struct S2Free
{
    void operator()(char* p) const { std::free(p); }
};
using S2FileData = std::unique_ptr<char[], S2Free>;

// NULL with errno set when the file cannot be opened or read, or does not fit
// into memory. The block has room for at least one byte, also for an empty file.
S2FileData s2ReadFile(const char* path, std::size_t& size);
