// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: bzip2 level 1 (1.2 MB of work memory in place of 7.6 MB) and no copy of the
// uncompressed data. compressFromFile() and decompressToFile() keep the data as it is.

#pragma once

#include <boost/filesystem/path.hpp>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

/// Holds compressed data
struct CompressedData
{
    CompressedData(const unsigned uncompressedLength = 0) : uncompressedLength(uncompressedLength) {}
    void clear()
    {
        uncompressedLength = 0;
        std::vector<char>().swap(data);
    }
    bool decompressToFile(const boost::filesystem::path& filePath, unsigned* checksum = nullptr) const;
    bool compressFromFile(const boost::filesystem::path& filePath, unsigned* checksum = nullptr);

    /// Uncompressed length
    unsigned uncompressedLength;
    /// Actual data
    std::vector<char> data;

    /// Fills the buffer and returns the number of bytes, 0 at the end
    using ReadFunc = std::function<size_t(char* buffer, size_t size)>;
    using WriteFunc = std::function<void(const char* data, size_t size)>;
    /// Compress all data from read in pieces
    static void compress(const ReadFunc& read, const WriteFunc& write);
    /// Decompress in pieces. Throws if the result does not have the given size
    static void decompress(const ReadFunc& read, const WriteFunc& write, size_t uncompressedSize);

    static std::vector<char> compress(const std::vector<char>& data);
    static std::vector<char> decompress(const std::vector<char>& data, size_t uncompressedSize);
};
