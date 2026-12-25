// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Included before Boost.Filesystem's operations.cpp, on the badge and on the PC.
//
// Boost calls two files the same when st_dev and st_ino are equal. ESP-IDF's
// FAT driver leaves both at 0, so every file is every other file: equivalent()
// is always true, and copy_file() refuses with EEXIST. Here a path gets a
// number made from its name, without regard to case, as FAT compares names.
// An open file has no name to ask for: it gets a number of its own.
#pragma once
#include <sys/stat.h>
#include <sys/types.h>

inline int s2_stat(const char* path, struct ::stat* st)
{
    const int result = ::stat(path, st);
    if(result != 0)
        return result;
    unsigned long long hash = 14695981039346656037ull; // FNV-1a
    for(const char* c = path; *c; c++)
    {
        if(*c == '/' && (c[1] == '/' || c[1] == '\0'))
            continue; // "a//b" and "a/b/" are "a/b"
        const unsigned char low = (*c >= 'A' && *c <= 'Z') ? *c + ('a' - 'A') : *c;
        hash = (hash ^ low) * 1099511628211ull;
    }
    // ino_t has 16 bits in some C libraries: st_dev takes the other half
    st->st_ino = static_cast<ino_t>(hash);
    st->st_dev = static_cast<dev_t>(hash >> 32);
    return result;
}

inline int s2_fstat(int fd, struct ::stat* st)
{
    const int result = ::fstat(fd, st);
    if(result == 0)
        st->st_ino = static_cast<ino_t>(fd + 1);
    return result;
}

// With arguments only: "struct ::stat" stays what it is
#define stat(path, st) s2_stat(path, st)
#define fstat(fd, st) s2_fstat(fd, st)
