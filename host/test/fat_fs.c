// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// LD_PRELOAD for the PC build: below $CI_ROOT the file system answers as FAT
// does through ESP-IDF 6.0.2 (components/fatfs/vfs/vfs_fat.c):
// - names are found without regard to case;
// - st_ino and st_dev are 0, and an open file has no times;
// - rename() does not replace a file;
// - a new name with one of "*:<>?| or a dot or space at its end is refused.
//   cc -shared -fPIC -o fat_fs.so host/test/fat_fs.c -ldl
#define _GNU_SOURCE
#include <dlfcn.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/syscall.h>
static int there(const char* p) { return syscall(SYS_faccessat, AT_FDCWD, p, F_OK) == 0; }
static DIR* (*r_opendir)(const char*);
static const char* fix(const char* p, char* out) {
    const char* root = getenv("CI_ROOT");
    if (!p || !root || strncmp(p, root, strlen(root)) || there(p)) return p;
    if (!r_opendir) r_opendir = dlsym(RTLD_NEXT, "opendir");
    size_t n = strlen(root); memcpy(out, root, n); out[n] = 0;
    const char* s = p + n;
    while (*s) {
        while (*s == '/') s++;
        if (!*s) break;
        const char* e = strchrnul(s, '/'); char part[NAME_MAX + 1]; size_t l = e - s; memcpy(part, s, l); part[l] = 0;
        size_t o = strlen(out); snprintf(out + o, PATH_MAX - o, "/%s", part);
        if (!there(out)) {
            out[o] = 0; DIR* d = r_opendir(out); struct dirent* x; int hit = 0;
            while (d && (x = readdir(d))) if (!strcasecmp(x->d_name, part)) { snprintf(out + o, PATH_MAX - o, "/%s", x->d_name); hit = 1; break; }
            if (d) closedir(d);
            if (!hit) return p;
            if (getenv("CI_LOG")) fprintf(stderr, "CI %s -> %s\n", p, out);
        }
        s = e;
    }
    return out;
}
static int below(const char* p) { const char* r = getenv("CI_ROOT"); return p && r && !strncmp(p, r, strlen(r)); }
static int bad(const char* p) {
    if (!below(p)) return 0;
    size_t n = strlen(p);
    int no = strpbrk(p, "\"*:<>?|") != NULL || (n && (p[n - 1] == ' ' || (p[n - 1] == '.' && n > 1 && p[n - 2] != '/' && p[n - 2] != '.')));
    if (no) { fprintf(stderr, "FAT refuses the name %s\n", p); errno = EINVAL; }
    return no;
}
#define REAL(name) static __typeof__(name)* real; if (!real) real = dlsym(RTLD_NEXT, #name); char b[PATH_MAX]
int open(const char* p, int f, ...) { va_list a; va_start(a, f); int m = va_arg(a, int); va_end(a); REAL(open); if ((f & O_CREAT) && bad(p)) return -1; return real(fix(p, b), f, m); }
int open64(const char* p, int f, ...) { va_list a; va_start(a, f); int m = va_arg(a, int); va_end(a); REAL(open64); if ((f & O_CREAT) && bad(p)) return -1; return real(fix(p, b), f, m); }
FILE* fopen(const char* p, const char* m) { REAL(fopen); if (*m != 'r' && bad(p)) return NULL; return real(fix(p, b), m); }
FILE* fopen64(const char* p, const char* m) { REAL(fopen64); if (*m != 'r' && bad(p)) return NULL; return real(fix(p, b), m); }
int stat(const char* p, struct stat* s) { REAL(stat); int r = real(fix(p, b), s); if (!r && below(p)) s->st_ino = 0, s->st_dev = 0; return r; }
static int open_below(int fd) {
    char l[64], b[PATH_MAX]; snprintf(l, sizeof l, "/proc/self/fd/%d", fd);
    ssize_t n = readlink(l, b, sizeof b - 1); if (n < 0) n = 0; b[n] = 0;
    return below(b);
}
#define FSTAT(name, type) int name(int fd, struct type* s) { \
    static __typeof__(name)* real; if (!real) real = dlsym(RTLD_NEXT, #name); int r = real(fd, s); \
    if (!r && open_below(fd)) s->st_ino = 0, s->st_dev = 0, s->st_mtime = s->st_atime = s->st_ctime = 0; \
    return r; }
FSTAT(fstat, stat)
FSTAT(fstat64, stat64)
int rename(const char* f, const char* t) {
    REAL(rename); char c[PATH_MAX];
    if (bad(t)) return -1;
    if (below(t) && there(fix(t, c))) { fprintf(stderr, "FAT: rename to %s, which exists\n", t); errno = EEXIST; return -1; }
    return real(fix(f, b), t);
}
int mkdir(const char* p, mode_t m) { REAL(mkdir); if (bad(p)) return -1; return real(fix(p, b), m); }
int unlink(const char* p) { REAL(unlink); return real(fix(p, b)); }
int remove(const char* p) { REAL(remove); return real(fix(p, b)); }
int lstat(const char* p, struct stat* s) { REAL(lstat); return real(fix(p, b), s); }
int stat64(const char* p, struct stat64* s) { REAL(stat64); int r = real(fix(p, b), s); if (!r && below(p)) s->st_ino = 0, s->st_dev = 0; return r; }
int access(const char* p, int m) { REAL(access); return real(fix(p, b), m); }
DIR* opendir(const char* p) { REAL(opendir); return real(fix(p, b)); }
int openat(int fd, const char* p, int f, ...) { va_list a; va_start(a, f); int m = va_arg(a, int); va_end(a); REAL(openat); return real(fd, fix(p, b), f, m); }
int statx(int fd, const char* p, int f, unsigned m, struct statx* s) { REAL(statx); return real(fd, fix(p, b), f, m, s); }
