// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Replaces libs/rttrConfig/src/RttrConfig.cpp and libutil's getExecutablePath.cpp: one folder for everything,
// /sd/settlers2 on the badge and $S2_ROOT on the PC. No search for the executable and no chdir (ESP-IDF 6.0.2's
// chdir() always fails with ENOSYS).
#include "RttrConfig.h"
#include "s25util/System.h"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace bfs = boost::filesystem;

// Scripts may only include files below their own folder, and the engine tests that by comparing the text of the
// paths: the folder must have one spelling, absolute and without "..".
static const std::string& root()
{
#ifdef S2_HOST
    static const std::string folder = [] {
        const char* env = std::getenv("S2_ROOT");
        char* full = env && *env ? ::realpath(env, nullptr) : nullptr;
        std::string result = full ? full : "";
        std::free(full);
        return result;
    }();
#else
    static const std::string folder = "/sd/settlers2";
#endif
    return folder;
}

std::string getExecutablePath()
{
    return root() + "/settlers2";
}

bfs::path RttrConfig::getPrefixPath()
{
    return root();
}

bfs::path RttrConfig::getSourceDir()
{
    return root();
}

bfs::path RttrConfig::getEnvOverride(const std::string&, const bfs::path& defaultPath)
{
    return defaultPath;
}

bool RttrConfig::init()
{
    if(root().empty())
    {
        std::fprintf(stderr, "S2_ROOT must name the folder that has S2, RTTR and user\n");
        return false;
    }
    prefixPath_ = homePath = root();
    pathMappings = {{"BIN", root()},   {"EXTRA_BIN", root()}, {"DATA", root()},           {"GAME", root() + "/S2"},
                    {"LIB", root()},   {"DRIVER", root()},    {"RTTR", root() + "/RTTR"}, {"USERDATA", root() + "/user"}};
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
            throw std::runtime_error("Invalid <RTTR_X> placeholder in " + path);
        out = it->second.string() + path.substr(end + 1);
    }
    bfs::path p(out);
    if(!p.is_absolute())
        p = prefixPath_ / p;
    return p.lexically_normal();
}

void RttrConfig::overridePathMapping(const std::string& id, const bfs::path& path)
{
    pathMappings[id] = path;
}
