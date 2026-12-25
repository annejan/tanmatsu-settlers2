// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
/* what boost::filesystem's operations.cpp misses in ESP-IDF 6.0.2: FAT has no links */
#pragma once
#include <sys/stat.h>
#include <sys/time.h>
#include <utime.h>
#include <errno.h>
#ifdef __cplusplus
extern "C" {
#endif
static inline int s25_lstat(const char* p, struct stat* s) { return stat(p, s); }
#define lstat s25_lstat
int utime(const char*, const struct utimbuf*);
#ifdef __cplusplus
}
#endif
