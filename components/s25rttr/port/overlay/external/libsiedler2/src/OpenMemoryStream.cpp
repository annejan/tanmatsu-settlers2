// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: see OpenMemoryStream.h

#include "OpenMemoryStream.h"
#include "ErrorCodes.h"
#include <cerrno>

namespace libsiedler2 {
int openMemoryStream(const boost::filesystem::path& filepath, MMStream& stream)
{
    if(filepath.empty())
        return ErrorCode::INVALID_BUFFER;
    if(stream.open(filepath))
        return ErrorCode::NONE;
    return errno == ENOENT || errno == ENOTDIR ? ErrorCode::FILE_NOT_FOUND : ErrorCode::FILE_NOT_ACCESSIBLE;
}

bool MMStream::open(const boost::filesystem::path& filepath)
{
    size_t size;
    S2FileData data = s2ReadFile(filepath.c_str(), size);
    if(!data)
    {
        const int err = errno;
        setstate(failbit);
        errno = err;
        return false;
    }
    buf_.set(std::move(data), size);
    clear();
    return true;
}
} // namespace libsiedler2
