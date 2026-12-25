// Shim for libsiedler2/OpenMemoryStream.h: ESP-IDF has no mmap. The whole file goes into one
// block of memory. Also removes Boost.Iostreams from the build.
#pragma once
#include <boost/filesystem/path.hpp>
#include <istream>
#include <memory>
#include <streambuf>

namespace libsiedler2 {
class MMStream : public std::istream
{
    struct Buf : std::streambuf
    {
        std::unique_ptr<char[]> mem;
        void set(std::unique_ptr<char[]> m, size_t n)
        {
            mem = std::move(m);
            setg(mem.get(), mem.get(), mem.get() + n);
        }
        pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode) override
        {
            char* base = dir == std::ios_base::beg ? eback() : dir == std::ios_base::cur ? gptr() : egptr();
            if(off < eback() - base || off > egptr() - base)
                return pos_type(off_type(-1));
            setg(eback(), base + off, egptr());
            return pos_type(gptr() - eback());
        }
        pos_type seekpos(pos_type p, std::ios_base::openmode m) override { return seekoff(off_type(p), std::ios_base::beg, m); }
    } buf_;

public:
    MMStream() : std::istream(nullptr) { rdbuf(&buf_); }
    bool open(const boost::filesystem::path& filepath);
};

int openMemoryStream(const boost::filesystem::path& filepath, MMStream& stream);
} // namespace libsiedler2
