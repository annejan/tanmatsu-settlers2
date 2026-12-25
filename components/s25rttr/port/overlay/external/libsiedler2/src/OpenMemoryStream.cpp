#include "OpenMemoryStream.h"
#include "libsiedler2/ErrorCodes.h"
#include <cstdio>
#include <new>
namespace libsiedler2 {
int openMemoryStream(const boost::filesystem::path& filepath, MMStream& stream)
{
    if(filepath.empty())
        return ErrorCode::INVALID_BUFFER;
    return stream.open(filepath) ? ErrorCode::NONE : ErrorCode::FILE_NOT_FOUND;
}
bool MMStream::open(const boost::filesystem::path& filepath)
{
    FILE* f = fopen(filepath.c_str(), "rb");
    if(!f)
        return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::unique_ptr<char[]> m(n >= 0 ? new(std::nothrow) char[n + 1] : nullptr);
    const bool ok = m && fread(m.get(), 1, n, f) == size_t(n);
    fclose(f);
    if(ok)
    {
        buf_.set(std::move(m), n);
        clear();
    } else
        setstate(failbit);
    return ok;
}
} // namespace libsiedler2
