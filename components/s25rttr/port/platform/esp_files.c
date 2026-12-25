// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// POSIX functions that picolibc declares and nobody defines in ESP-IDF 6.0.2.
// FAT has no links and no permissions of its own.
#ifdef ESP_PLATFORM

#include <errno.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// The frame limiter sleeps with it. IDF's usleep() busy-waits below one tick
// and rounds up above it.
int nanosleep(const struct timespec* want, struct timespec* left) {
    if (want->tv_sec < 0 || want->tv_nsec < 0 || want->tv_nsec > 999999999L) {
        errno = EINVAL;
        return -1;
    }
    for (time_t s = want->tv_sec; s > 0; s--) {
        usleep(1000000);
    }
    usleep((useconds_t)(want->tv_nsec / 1000));
    if (left) {
        left->tv_sec  = 0;
        left->tv_nsec = 0;
    }
    return 0;
}

ssize_t readlink(const char* restrict path, char* restrict buf, size_t size) {
    (void)path;
    (void)buf;
    (void)size;
    errno = EINVAL;  // what POSIX says for a file that is not a link
    return -1;
}

int symlink(const char* target, const char* path) {
    (void)target;
    (void)path;
    errno = ENOSYS;
    return -1;
}

int fchmod(int fd, mode_t mode) {
    (void)fd;
    (void)mode;
    return 0;  // as IDF's chmod()
}

#endif
