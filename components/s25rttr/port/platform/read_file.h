// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A whole file into one block of memory, and large parts of a file. The SD card's driver moves data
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

// Part of a file from this place on, and data behind the end of a file, both
// through a buffer of 64 KB that suits the card. False with errno set when
// not all of it was read or written.
bool s2ReadFrom(const char* path, std::size_t pos, void* data, std::size_t size);
bool s2WriteFile(const char* path, const void* data, std::size_t size); // a new file, or in place of the old one
bool s2AppendTo(const char* path, const void* data, std::size_t size);
