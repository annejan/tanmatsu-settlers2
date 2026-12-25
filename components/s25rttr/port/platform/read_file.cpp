// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#include "read_file.h"
#include <cerrno>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

S2FileData s2ReadFile(const char* path, std::size_t& size)
{
    constexpr std::size_t line = 128;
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
        // Not std::aligned_alloc: the badge's C library has only the global one.
        data.reset(static_cast<char*>(::aligned_alloc(line, (want / line + 1) * line)));
        if(!data)
            errno = ENOMEM;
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
