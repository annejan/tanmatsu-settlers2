// Replaces libs/rttrConfig/src/RttrConfig.cpp and libutil's getExecutablePath.cpp: one fixed folder on the card,
// no executable to look for, no chdir (ESP-IDF 6.0.2's chdir() always fails with ENOSYS).
#include "RttrConfig.h"
#include "s25util/System.h"
#include <boost/filesystem/operations.hpp>
#include <stdexcept>
#ifndef S2_ROOT
#    define S2_ROOT "/sd/settlers2"
#endif
namespace bfs = boost::filesystem;
std::string getExecutablePath() { return S2_ROOT "/settlers2"; }
bfs::path RttrConfig::getPrefixPath() { return S2_ROOT; }
bfs::path RttrConfig::getSourceDir() { return S2_ROOT; }
bfs::path RttrConfig::getEnvOverride(const std::string&, const bfs::path& d) { return d; }
bool RttrConfig::init()
{
    prefixPath_ = homePath = S2_ROOT;
    pathMappings = {{"BIN", S2_ROOT},          {"EXTRA_BIN", S2_ROOT}, {"DATA", S2_ROOT},
                    {"GAME", S2_ROOT "/S2"},   {"LIB", S2_ROOT},       {"DRIVER", S2_ROOT},
                    {"RTTR", S2_ROOT "/RTTR"}, {"USERDATA", S2_ROOT "/user"}};
    return true;
}
bfs::path RttrConfig::expandPath(const std::string& path) const
{
    if(path.empty())
        return prefixPath_;
    std::string out = path;
    if(path[0] == '<')
    {
        const size_t end = path.find('>');
        const auto it = (path.compare(0, 6, "<RTTR_") == 0 && end != std::string::npos) ?
                          pathMappings.find(path.substr(6, end - 6)) :
                          pathMappings.end();
        if(it == pathMappings.end())
            throw std::runtime_error("Invalid <RTTR_X> placeholder found!");
        out = it->second.string() + path.substr(end + 1);
    }
    bfs::path p(out);
    if(!p.is_absolute())
        p = prefixPath_ / p;
    return p.lexically_normal();
}
void RttrConfig::overridePathMapping(const std::string& id, const bfs::path& path) { pathMappings[id] = path; }
