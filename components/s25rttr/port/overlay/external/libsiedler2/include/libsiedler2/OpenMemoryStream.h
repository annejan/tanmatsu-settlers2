// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: MMStream reads the whole file into memory. The
// badge has no mmap, and Boost.Iostreams is not in the build.

#pragma once

#include "read_file.h"
#include <boost/filesystem/path.hpp>
#include <istream>
#include <streambuf>

namespace libsiedler2 {
class MMStream : public std::istream
{
    struct Buf : std::streambuf
    {
        S2FileData mem;
        void set(S2FileData m, size_t n)
        {
            mem = std::move(m);
            setg(mem.get(), mem.get(), mem.get() + n);
        }
        pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode) override
        {
            const off_type base = dir == std::ios_base::beg ? 0 : dir == std::ios_base::cur ? gptr() - eback() : egptr() - eback();
            const off_type pos = base + off;
            if(pos < 0 || pos > egptr() - eback())
                return pos_type(off_type(-1));
            setg(eback(), eback() + pos, egptr());
            return pos_type(pos);
        }
        pos_type seekpos(pos_type p, std::ios_base::openmode m) override { return seekoff(off_type(p), std::ios_base::beg, m); }
    } buf_;

public:
    MMStream() : std::istream(nullptr) { rdbuf(&buf_); }
    /// False with errno set when the file could not be read
    bool open(const boost::filesystem::path& filepath);
};

/// Open the given memory stream from a file and return an ErrorCode
int openMemoryStream(const boost::filesystem::path& filepath, MMStream& stream);
} // namespace libsiedler2
