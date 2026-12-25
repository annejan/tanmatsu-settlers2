// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#include "read_file.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr std::size_t line = 128, sector = 512, pieceSize = 64 * 1024;

S2FileData alignedBuffer(std::size_t size)
{
    // Not std::aligned_alloc: the badge's C library has only the global one.
    S2FileData data(static_cast<char*>(::aligned_alloc(line, (size + line - 1) / line * line)));
    if(!data)
        errno = ENOMEM;
    return data;
}

// step(buffer, at, size) moves bytes [at, at + size) of the data. The first
// piece only fills up a sector of the file: the others start on one.
template<class Step>
bool inPieces(int fd, std::size_t pos, std::size_t size, Step&& step)
{
    if(fd < 0)
        return false;
    const S2FileData buffer = alignedBuffer(pieceSize);
    bool ok = buffer != nullptr;
    std::size_t piece = pos % sector ? sector - pos % sector : pieceSize;
    for(std::size_t at = 0; ok && at < size; at += piece, piece = pieceSize)
    {
        piece = std::min(piece, size - at);
        ok = step(buffer.get(), at, piece);
    }
    const int err = errno;
    if(::close(fd) != 0)
        return false;
    errno = err;
    return ok;
}

bool all(ssize_t done, std::size_t want)
{
    if(done >= 0 && static_cast<std::size_t>(done) != want)
        errno = EIO;
    return done >= 0 && static_cast<std::size_t>(done) == want;
}
} // namespace

bool s2ReadFrom(const char* path, std::size_t pos, void* data, std::size_t size)
{
    const int fd = ::open(path, O_RDONLY);
    if(fd >= 0 && ::lseek(fd, static_cast<off_t>(pos), SEEK_SET) < 0)
    {
        ::close(fd);
        return false;
    }
    return inPieces(fd, pos, size, [fd, data](char* buffer, std::size_t at, std::size_t n) {
        if(!all(::read(fd, buffer, n), n))
            return false;
        std::memcpy(static_cast<char*>(data) + at, buffer, n);
        return true;
    });
}

bool s2WriteFile(const char* path, const void* data, std::size_t size)
{
    const int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    return fd >= 0 && ::close(fd) == 0 && s2AppendTo(path, data, size);
}

bool s2AppendTo(const char* path, const void* data, std::size_t size)
{
    const int fd = ::open(path, O_WRONLY);
    const off_t end = fd < 0 ? 0 : ::lseek(fd, 0, SEEK_END);
    if(end < 0)
    {
        ::close(fd);
        return false;
    }
    return inPieces(fd, static_cast<std::size_t>(end), size, [fd, data](char* buffer, std::size_t at, std::size_t n) {
        std::memcpy(buffer, static_cast<const char*>(data) + at, n);
        return all(::write(fd, buffer, n), n);
    });
}

S2FileData s2ReadFile(const char* path, std::size_t& size)
{
    size = 0;
    const int fd = ::open(path, O_RDONLY);
    if(fd < 0)
        return nullptr;

    S2FileData data;
    struct stat st;
    if(::fstat(fd, &st) == 0)
    {
        if(S_ISDIR(st.st_mode))
        {
            ::close(fd);
            errno = EISDIR;
            return nullptr;
        }
        const std::size_t want = static_cast<std::size_t>(st.st_size);
        data = alignedBuffer(want + 1);
        while(data && size < want)
        {
            const ssize_t n = ::read(fd, data.get() + size, want - size);
            if(n > 0)
                size += static_cast<std::size_t>(n);
            else if(n == 0 || errno != EINTR)
            {
                if(n == 0)
                    errno = EIO;
                data.reset();
            }
        }
    }
    const int err = errno;
    ::close(fd);
    errno = err;
    return data;
}
