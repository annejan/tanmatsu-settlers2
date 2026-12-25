// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The tar archive comes out of the decompressor into one ring of 64 KB, which
// is also its window (deflate looks back 32 KB). Tar puts everything at
// multiples of 512 bytes, so a file's data in the ring always starts on a
// cache line and goes to the card without another copy: the SD driver is
// about four times faster with such buffers.
#include "unpack.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(S2_HOST) && !defined(S2_UNPACK_TINFL)
#    define S2_UNPACK_ZLIB 1
#    include <zlib.h>
#else
#    include "miniz.h"  // in the ESP32-P4's ROM
#endif

#define BLOCK      (64 * 1024)
#define LINE       128
#define TAR_BLOCK  512
#define LONG_BLOCK 1024  // the most that is read of a pax header
#define MAX_PATH   512

typedef struct {
    void (*progress)(const char* name, unsigned percent);
    const char* folder;
    const char* name;  // the archive's

    int      in_fd;
    uint8_t* in;  // BLOCK bytes, aligned
    size_t   in_pos, in_len;
    uint64_t in_total, in_size;
    unsigned percent;

    uint8_t* ring;      // BLOCK bytes, aligned
    size_t   ring_end;  // where the decompressor writes next
    uint64_t out_total;
    uint32_t crc;
    bool     stream_end;

    // What the tar reader is in: the header, a file, an extra header, or the
    // zero blocks at the end.
    enum { TAR_HEADER, TAR_FILE, TAR_EXTRA, TAR_END } state;
    uint64_t data_left;  // of the member, without the fill bytes
    size_t   fill_left;
    int      out_fd;
    char     path[MAX_PATH];
    char     extra[LONG_BLOCK + 1];
    size_t   extra_len;
    unsigned files;

#ifdef S2_UNPACK_ZLIB
    z_stream z;
#else
    tinfl_decompressor z;
#endif
} unpacker;

static char last_error[256];

const char* s2_unpack_error(void) {
    return last_error;
}

__attribute__((format(printf, 2, 3))) static bool fail(const unpacker* u, const char* format, ...) {
    int     n = snprintf(last_error, sizeof(last_error), "%.80s: ", u->name);
    va_list args;
    va_start(args, format);
    vsnprintf(last_error + n, sizeof(last_error) - (size_t)n, format, args);
    va_end(args);
    return false;
}

static bool fail_write(const unpacker* u) {
    if (errno == ENOSPC) {
        return fail(u, "the SD card is full");
    }
    return fail(u, "cannot write %.100s (%s)", u->path + strlen(u->folder) + 1, strerror(errno));
}

// ---- The packed side ------------------------------------------------------

// Makes in[in_pos] valid. False at the end of the file or after an error.
static bool more_input(unpacker* u) {
    if (u->in_pos < u->in_len) {
        return true;
    }
    size_t len = 0;
    while (len < BLOCK) {
        ssize_t n = read(u->in_fd, u->in + len, BLOCK - len);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0) {
            return fail(u, "cannot read the archive (%s)", strerror(errno));
        }
        if (n == 0) {
            break;
        }
        len += (size_t)n;
    }
    u->in_pos    = 0;
    u->in_len    = len;
    u->in_total += len;
    if (len == 0) {
        return fail(u, "the archive is cut short: copy it to the card again");
    }
    return true;
}

static int next_byte(unpacker* u) {
    return more_input(u) ? u->in[u->in_pos++] : -1;
}

static void report(unpacker* u) {
    uint64_t done    = u->in_total - (u->in_len - u->in_pos);
    unsigned percent = u->in_size ? (unsigned)(done * 100 / u->in_size) : 100;
    if (percent > 100) {
        percent = 100;
    }
    if (u->progress && percent != u->percent) {
        u->percent = percent;
        u->progress(u->name, percent);
    }
}

// The gzip header of RFC 1952.
static bool gzip_header(unpacker* u) {
    uint8_t head[10];
    for (int i = 0; i < 10; i++) {
        int c = next_byte(u);
        if (c < 0) {
            return false;
        }
        head[i] = (uint8_t)c;
    }
    if (head[0] != 0x1F || head[1] != 0x8B || head[2] != 8 || (head[3] & 0xE0) != 0) {
        return fail(u, "this is not a gzip file");
    }
    const unsigned flags = head[3];
    unsigned       skip  = 0;
    if (flags & 4) {  // extra field
        int lo = next_byte(u), hi = next_byte(u);
        if (lo < 0 || hi < 0) {
            return false;
        }
        skip = (unsigned)lo | (unsigned)hi << 8;
    }
    while (skip-- > 0) {
        if (next_byte(u) < 0) {
            return false;
        }
    }
    for (unsigned text = 8; text <= 16; text *= 2) {  // file name, comment
        int c = (flags & text) ? 1 : 0;
        while (c != 0) {
            if ((c = next_byte(u)) < 0) {
                return false;
            }
        }
    }
    return !(flags & 2) || (next_byte(u) >= 0 && next_byte(u) >= 0);  // header CRC
}

static bool inflate_begin(unpacker* u) {
#ifdef S2_UNPACK_ZLIB
    memset(&u->z, 0, sizeof(u->z));
    return inflateInit2(&u->z, -MAX_WBITS) == Z_OK || fail(u, "not enough memory");
#else
    tinfl_init(&u->z);
    return true;
#endif
}

static void inflate_done(unpacker* u) {
#ifdef S2_UNPACK_ZLIB
    inflateEnd(&u->z);
#else
    (void)u;
#endif
}

// Unpacks some bytes to the ring at ring_end, never over its end. *made is
// their number.
static bool inflate_some(unpacker* u, size_t* made) {
    *made = 0;
    while (*made == 0 && !u->stream_end) {
        if (!more_input(u)) {
            return false;
        }
        const size_t room = BLOCK - u->ring_end;
#ifdef S2_UNPACK_ZLIB
        u->z.next_in   = u->in + u->in_pos;
        u->z.avail_in  = (uInt)(u->in_len - u->in_pos);
        u->z.next_out  = u->ring + u->ring_end;
        u->z.avail_out = (uInt)room;
        const int r    = inflate(&u->z, Z_NO_FLUSH);
        u->in_pos      = u->in_len - u->z.avail_in;
        *made          = room - u->z.avail_out;
        u->stream_end  = r == Z_STREAM_END;
        const bool bad = r != Z_OK && r != Z_STREAM_END;
#else
        size_t             used   = u->in_len - u->in_pos;
        size_t             out    = room;
        const tinfl_status r      = tinfl_decompress(&u->z, u->in + u->in_pos, &used, u->ring, u->ring + u->ring_end, &out,
                                                     TINFL_FLAG_HAS_MORE_INPUT);
        u->in_pos                += used;
        *made                     = out;
        u->stream_end             = r == TINFL_STATUS_DONE;
        const bool bad            = r < TINFL_STATUS_DONE;
#endif
        if (bad) {
            return fail(u, "the archive is damaged: copy it to the card again");
        }
    }
    return true;
}

// The 8 bytes behind the deflate data: CRC and length.
static bool gzip_trailer(unpacker* u) {
    uint8_t  tail[8];
    unsigned have = 0;
#ifndef S2_UNPACK_ZLIB
    // The ROM's decompressor reads ahead and keeps whole bytes in its bit
    // buffer at the end, behind the unused bits of the last byte.
    unsigned bits = u->z.m_num_bits;
    uint32_t held = (uint32_t)(u->z.m_bit_buf >> (bits & 7));
    for (bits &= ~7U; bits > 0; bits -= 8, held >>= 8) {
        tail[have++] = (uint8_t)held;
    }
#endif
    while (have < sizeof(tail)) {
        int c = next_byte(u);
        if (c < 0) {
            return false;
        }
        tail[have++] = (uint8_t)c;
    }
    const uint32_t crc = (uint32_t)tail[0] | (uint32_t)tail[1] << 8 | (uint32_t)tail[2] << 16 | (uint32_t)tail[3] << 24;
    const uint32_t len = (uint32_t)tail[4] | (uint32_t)tail[5] << 8 | (uint32_t)tail[6] << 16 | (uint32_t)tail[7] << 24;
    if (crc != u->crc || len != (uint32_t)u->out_total) {
        return fail(u, "the archive is damaged (wrong check sum): copy it to the card again");
    }
    return true;
}

// ---- The tar side ---------------------------------------------------------

// A number in octal digits. False when it is something else, also for the
// base-256 numbers of files over 8 GB.
static bool octal(const uint8_t* p, size_t n, uint64_t* value) {
    *value   = 0;
    size_t i = 0;
    while (i < n && p[i] == ' ') {
        i++;
    }
    for (; i < n && p[i] >= '0' && p[i] <= '7'; i++) {
        *value = *value * 8 + (uint64_t)(p[i] - '0');
    }
    return i == n || p[i] == 0 || p[i] == ' ';
}

// Puts the folder and the member's name together in path. *skip: the member
// is the folder itself ("./").
static bool member_path(unpacker* u, const uint8_t* h, bool* skip) {
    char name[100 + 1 + 155 + 1] = "";
    if (memcmp(h + 257, "ustar\0", 6) == 0 && h[345] != 0) {
        snprintf(name, sizeof(name), "%.155s/", (const char*)h + 345);
    }
    const size_t prefix = strlen(name);
    snprintf(name + prefix, sizeof(name) - prefix, "%.100s", (const char*)h);

    if (name[0] == '/' || strchr(name, '\\') != NULL) {  // FatFs takes both slashes
        return fail(u, "\"%.80s\" in the archive is not below its folder", name);
    }
    size_t at = strlen(u->folder);
    if (at + 1 + sizeof(name) > sizeof(u->path)) {
        return fail(u, "the folder's name is too long");
    }
    memcpy(u->path, u->folder, at);
    *skip = true;
    for (const char* part = name; *part;) {
        const size_t len = strcspn(part, "/");
        if (len == 2 && memcmp(part, "..", 2) == 0) {
            return fail(u, "\"%.80s\" in the archive is not below its folder", name);
        }
        if (len > 0 && !(len == 1 && part[0] == '.')) {
            u->path[at++] = '/';
            memcpy(u->path + at, part, len);
            at    += len;
            *skip  = false;
        }
        part += len;
        part += *part == '/';
    }
    u->path[at] = 0;
    return true;
}

// Makes the folders above path, and path itself when that is a folder.
static bool make_folders(unpacker* u, bool also_last) {
    for (char* p = u->path + strlen(u->folder) + 1;; p++) {
        const char c = *p;
        if (c == '/' || (c == 0 && also_last)) {
            *p              = 0;
            struct stat st;
            const int   err = mkdir(u->path, 0777) == 0 ? 0 : errno;
            if (err != 0 && (stat(u->path, &st) != 0 || !S_ISDIR(st.st_mode))) {
                errno = err;
                return fail_write(u);
            }
            *p = c;
        }
        if (c == 0) {
            return true;
        }
    }
}

static bool open_file(unpacker* u) {
    const int flags = O_WRONLY | O_CREAT | O_TRUNC;
    u->out_fd       = open(u->path, flags, 0666);
    if (u->out_fd < 0) {  // most likely the archive has no entry for the folder
        if (!make_folders(u, false)) {
            return false;
        }
        u->out_fd = open(u->path, flags, 0666);
    }
    u->files++;
    return u->out_fd >= 0 || fail_write(u);
}

static bool close_file(unpacker* u) {
    const int fd = u->out_fd;
    u->out_fd    = -1;
    return fd < 0 || close(fd) == 0 || fail_write(u);
}

static bool tar_header(unpacker* u, const uint8_t* h) {
    unsigned sum = 0, set = 0;
    for (int i = 0; i < TAR_BLOCK; i++) {
        sum += (i >= 148 && i < 156) ? ' ' : h[i];
        set |= h[i];
    }
    if (set == 0) {
        u->state = TAR_END;
        return true;
    }
    uint64_t want, size;
    if (!octal(h + 148, 8, &want) || want != sum) {
        return u->files ? fail(u, "the archive is damaged: copy it to the card again")
                        : fail(u, "there is no tar archive in the gzip file");
    }
    if (!octal(h + 124, 12, &size)) {
        return fail(u, "a file in the archive is too large");
    }
    const char type = (char)h[156];
    bool       skip;
    u->data_left = size;
    u->fill_left = (size_t)(-size & (TAR_BLOCK - 1));
    switch (type) {
        case 0:
        case '0':
        case '7':
            if (!member_path(u, h, &skip)) {
                return false;
            }
            if (skip) {
                return fail(u, "a file in the archive has no name");
            }
            u->state = TAR_FILE;
            return open_file(u);
        case '5':
            u->data_left = u->fill_left = 0;
            return member_path(u, h, &skip) && (skip || make_folders(u, true));
        case 'x':
        case 'g':
            if (size > LONG_BLOCK) {  // a name could be in the part that does not fit
                return fail(u, "the archive has long extra headers: make it with tar --format=ustar");
            }
            u->extra_len = 0;
            u->state     = TAR_EXTRA;
            return true;
        case 'L':
            return fail(u, "a name in the archive is too long: make it with tar --format=ustar");
        default:
            return fail(u, "the archive has links or special files: only files and folders can be unpacked");
    }
}

// A pax header. Times and owners do not matter here; a name or a size that
// does not fit into the normal header does.
static bool tar_extra(unpacker* u) {
    static const char* const matter[] = {" path=", " size=", " linkpath="};
    for (size_t i = 0; i < u->extra_len; i++) {  // so that strstr() sees all of it
        if (u->extra[i] == 0) {
            u->extra[i] = '?';
        }
    }
    u->extra[u->extra_len] = 0;
    for (size_t i = 0; i < sizeof(matter) / sizeof(matter[0]); i++) {
        if (strstr(u->extra, matter[i])) {
            return fail(u, "a name in the archive is too long: make it with tar --format=ustar");
        }
    }
    return true;
}

static bool write_all(unpacker* u, const uint8_t* p, size_t n) {
    while (n > 0) {
        ssize_t w = write(u->out_fd, p, n);
        if (w < 0 && errno == EINTR) {
            continue;
        }
        if (w <= 0) {
            errno = w == 0 ? ENOSPC : errno;  // FatFs writes less when the card is full
            return fail_write(u);
        }
        p += w;
        n -= (size_t)w;
    }
    return true;
}

// Takes n bytes of the tar archive. *used is less than n only when a header
// is not complete yet; it always starts at a multiple of 512.
static bool tar_feed(unpacker* u, const uint8_t* p, size_t n, size_t* used) {
    *used = 0;
    while (*used < n) {
        const uint8_t* at   = p + *used;
        const size_t   left = n - *used;
        if (u->state == TAR_END) {
            *used = n;
        } else if (u->state == TAR_HEADER) {
            if (left < TAR_BLOCK) {
                return true;
            }
            if (!tar_header(u, at)) {
                return false;
            }
            *used += TAR_BLOCK;
        } else if (u->data_left > 0) {
            const size_t part = u->data_left < left ? (size_t)u->data_left : left;
            // Whole blocks only, but for the file's end: the card is slow with parts of a sector.
            const size_t take = part == u->data_left ? part : part & ~(size_t)(TAR_BLOCK - 1);
            if (take == 0) {
                return true;
            }
            if (u->state == TAR_FILE) {
                if (!write_all(u, at, take)) {
                    return false;
                }
            } else {
                const size_t keep = take < LONG_BLOCK - u->extra_len ? take : LONG_BLOCK - u->extra_len;
                memcpy(u->extra + u->extra_len, at, keep);
                u->extra_len += keep;
            }
            u->data_left -= take;
            *used        += take;
        } else {
            const size_t take  = u->fill_left < left ? u->fill_left : left;
            u->fill_left      -= take;
            *used             += take;
        }
        // The end of a member; an empty file ends right behind its header.
        if (u->state != TAR_HEADER && u->state != TAR_END && u->data_left == 0 && u->fill_left == 0) {
            if (u->state == TAR_FILE ? !close_file(u) : !tar_extra(u)) {
                return false;
            }
            u->state = TAR_HEADER;
        }
    }
    return true;
}

static bool unpack_stream(unpacker* u) {
    size_t start = 0;  // what the tar reader has not taken yet: ring[start..ring_end)
    if (!gzip_header(u) || !inflate_begin(u)) {
        return false;
    }
    bool ok = true;
    while (ok && !u->stream_end) {
        size_t made, used;
        ok = inflate_some(u, &made);
        if (!ok) {
            break;
        }
#ifdef S2_UNPACK_ZLIB
        u->crc = (uint32_t)crc32(u->crc, u->ring + u->ring_end, (uInt)made);
#else
        u->crc = mz_crc32(u->crc, u->ring + u->ring_end, made);
#endif
        u->out_total += made;
        u->ring_end  += made;
        // The ring's end is a multiple of 512 of the archive too: nothing is left over there.
        ok     = tar_feed(u, u->ring + start, u->ring_end - start, &used);
        start += used;
        if (u->ring_end == BLOCK) {
            u->ring_end = 0;
            start       = 0;
        }
        report(u);
    }
    inflate_done(u);
    if (!ok || !gzip_trailer(u)) {
        return false;
    }
    if (u->state != TAR_END) {
        return fail(u, "the archive is cut short: copy it to the card again");
    }
    return u->files > 0 || fail(u, "the archive is empty");
}

static bool unpack_one(const char* folder, const char* name, void (*progress)(const char*, unsigned)) {
    char      from[MAX_PATH], to[MAX_PATH];
    unpacker  none = {.name = name, .folder = folder};
    unpacker* u    = calloc(1, sizeof(*u));
    uint8_t*  mem  = aligned_alloc(LINE, 2 * BLOCK);
    bool      ok   = false;

    const int n = snprintf(from, sizeof(from), "%s/%s", folder, name);
    if (!u || !mem) {
        fail(&none, "not enough memory");
    } else if (n < 0 || (size_t)n + 6 > sizeof(to)) {
        fail(&none, "the folder's name is too long");
    } else {
        *u          = none;
        u->progress = progress;
        u->in       = mem;
        u->ring     = mem + BLOCK;
        u->percent  = ~0U;
        u->out_fd   = -1;
        u->in_fd    = open(from, O_RDONLY);
        struct stat st;
        if (u->in_fd < 0 || fstat(u->in_fd, &st) != 0) {
            fail(u, "cannot open the archive (%s)", strerror(errno));
        } else {
            u->in_size = (uint64_t)st.st_size;
            ok         = unpack_stream(u);
        }
        if (u->out_fd >= 0) {
            close(u->out_fd);
        }
        if (u->in_fd >= 0) {
            close(u->in_fd);
        }
    }
    free(mem);
    free(u);
    if (ok) {
        if (progress) {
            progress(name, 100);
        }
        memcpy(to, from, (size_t)n);
        memcpy(to + n, ".done", 6);
        unlink(to);  // FAT cannot rename over a file
        if (rename(from, to) != 0) {
            ok = fail(&none, "is unpacked, but cannot be renamed (%s)", strerror(errno));
        }
    }
    return ok;
}

// The first *.tgz by name. macOS puts a "._name.tgz" beside each file on a FAT card.
static bool find_archive(const char* folder, char* name, size_t size) {
    DIR* dir = opendir(folder);
    name[0]  = 0;
    if (!dir) {
        return false;
    }
    for (struct dirent* e; (e = readdir(dir)) != NULL;) {
        const size_t n = strlen(e->d_name);
        if (n > 4 && n < size && e->d_name[0] != '.' && strcasecmp(e->d_name + n - 4, ".tgz") == 0 &&
            (name[0] == 0 || strcmp(e->d_name, name) < 0)) {
            memcpy(name, e->d_name, n + 1);
        }
    }
    closedir(dir);
    return name[0] != 0;
}

int s2_unpack_archives(const char* folder, void (*progress)(const char* name, unsigned percent)) {
    char name[256];
    int  count    = 0;
    last_error[0] = 0;
    // The folder is read again each time: the rename changes it.
    while (find_archive(folder, name, sizeof(name))) {
        if (!unpack_one(folder, name, progress)) {
            return -1;
        }
        count++;
    }
    return count;
}
