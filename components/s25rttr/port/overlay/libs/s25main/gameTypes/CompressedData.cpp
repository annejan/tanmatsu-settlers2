// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: see CompressedData.h

#include "CompressedData.h"
#include "FileChecksum.h"
#include "helpers/format.hpp"
#include "read_file.h"
#include "s25util/Log.h"
#include <boost/filesystem/operations.hpp>
#include <bzlib.h>
#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {
constexpr size_t PIECE_SIZE = 16 * 1024;

/// Read function for data in memory
CompressedData::ReadFunc readFrom(const std::vector<char>& data)
{
    return [&data, pos = size_t(0)](char* buffer, size_t size) mutable {
        size = std::min(size, data.size() - pos);
        std::copy_n(data.data() + pos, size, buffer);
        pos += size;
        return size;
    };
}

/// Write function which adds to the data
CompressedData::WriteFunc appendTo(std::vector<char>& result)
{
    return [&result](const char* data, size_t size) { result.insert(result.end(), data, data + size); };
}

struct BzStream
{
    bz_stream stream;
    int (*const end)(bz_stream*);
    std::unique_ptr<char[]> in, out;

    explicit BzStream(int (*end)(bz_stream*)) : end(end), in(new char[PIECE_SIZE]), out(new char[PIECE_SIZE])
    {
        std::memset(&stream, 0, sizeof(stream));
        nextOut();
    }
    ~BzStream() { end(&stream); }
    void nextOut()
    {
        stream.next_out = out.get();
        stream.avail_out = PIECE_SIZE;
    }
    void readIn(const CompressedData::ReadFunc& read)
    {
        stream.next_in = in.get();
        stream.avail_in = static_cast<unsigned>(read(in.get(), PIECE_SIZE));
    }
    size_t getOutSize() const { return PIECE_SIZE - stream.avail_out; }
    void writeOut(const CompressedData::WriteFunc& write)
    {
        if(getOutSize())
            write(out.get(), getOutSize());
        nextOut();
    }
};
} // namespace

// Server and client are the same program here: the data between them is not packed. Packing a savegame of 2.6 MB twice
// took most of the 28 s from the choice of the file to the lobby on the badge.
bool CompressedData::decompressToFile(const boost::filesystem::path& filePath, unsigned* checksum) const
{
    if(data.size() != uncompressedLength || !s2WriteFile(filePath.string().c_str(), data.data(), data.size()))
    {
        LOG.write("FATAL ERROR: can't write to %1%\n") % filePath;
        return false;
    }
    if(checksum)
        *checksum = calcChecksumOfBuffer(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    return true;
}

bool CompressedData::compressFromFile(const boost::filesystem::path& filePath, unsigned* checksum /* = nullptr */)
{
    clear();
    boost::system::error_code ec;
    const auto size = boost::filesystem::file_size(filePath, ec);
    bool ok = !ec;
    try
    {
        if(ok)
            data.resize(size);
    } catch(const std::exception&)
    {
        ok = false; // no memory
    }
    if(!ok || !s2ReadFrom(filePath.string().c_str(), 0, data.data(), size))
    {
        LOG.write("Could not read from %1%\n") % filePath;
        clear();
        return false;
    }
    uncompressedLength = size;
    if(checksum)
        *checksum = calcChecksumOfBuffer(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    return true;
}

void CompressedData::compress(const ReadFunc& read, const WriteFunc& write)
{
    BzStream bz(BZ2_bzCompressEnd);
    int err = BZ2_bzCompressInit(&bz.stream, 1, 0, 250);
    if(err != BZ_OK)
        throw std::runtime_error(helpers::format("BZ2_bzCompressInit failed with error: %1%", err));
    int action = BZ_RUN;
    while(err != BZ_STREAM_END)
    {
        if(action == BZ_RUN && bz.stream.avail_in == 0)
        {
            bz.readIn(read);
            if(bz.stream.avail_in == 0)
                action = BZ_FINISH;
        }
        err = BZ2_bzCompress(&bz.stream, action);
        if(err < 0)
            throw std::runtime_error(helpers::format("BZ2_bzCompress failed with error: %1%", err));
        if(bz.stream.avail_out == 0 || err == BZ_STREAM_END)
            bz.writeOut(write);
    }
}

void CompressedData::decompress(const ReadFunc& read, const WriteFunc& write, size_t const uncompressedSize)
{
    BzStream bz(BZ2_bzDecompressEnd);
    int err = BZ2_bzDecompressInit(&bz.stream, 0, 0);
    if(err != BZ_OK)
        throw std::runtime_error(helpers::format("BZ2_bzDecompressInit failed with error: %1%", err));
    size_t outLength = 0;
    while(err != BZ_STREAM_END)
    {
        if(bz.stream.avail_in == 0)
            bz.readIn(read);
        const bool isInputEnd = bz.stream.avail_in == 0;
        err = BZ2_bzDecompress(&bz.stream);
        if(err < 0)
            throw std::runtime_error(helpers::format("BZ2_bzDecompress failed with error: %1%", err));
        const size_t size = bz.getOutSize();
        if(isInputEnd && size == 0 && err != BZ_STREAM_END)
            throw std::runtime_error(
              helpers::format("BZ2_bzDecompress failed with error: %1%", static_cast<int>(BZ_UNEXPECTED_EOF)));
        outLength += size;
        if(outLength > uncompressedSize)
            break;
        bz.writeOut(write);
    }
    if(outLength != uncompressedSize)
        throw std::runtime_error(
          helpers::format("Length mismatch after decompressing. Expected: %1%, got %2%", uncompressedSize, outLength));
}

std::vector<char> CompressedData::compress(const std::vector<char>& data)
{
    std::vector<char> compressedData;
    compress(readFrom(data), appendTo(compressedData));
    compressedData.shrink_to_fit();
    return compressedData;
}

std::vector<char> CompressedData::decompress(const std::vector<char>& data, size_t const uncompressedSize)
{
    std::vector<char> uncompressedData;
    uncompressedData.reserve(uncompressedSize);
    decompress(readFrom(data), appendTo(uncompressedData), uncompressedSize);
    return uncompressedData;
}
