// The start-up of libs/s25client/s25client.cpp without program options, signals, migration and the crash upload.
#include "GameManager.h"
#include "GlobalVars.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "SoundManager.h"
#include "WindowManager.h"
#include "drivers/AudioDriverWrapper.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "ogl/glAllocator.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/LocaleHelper.h"
#include "s25util/Log.h"
#include <boost/filesystem/operations.hpp>
#include <cstdio>
#include <cstdlib>
namespace bfs = boost::filesystem;
static int run()
{
    if(!LocaleHelper::init() || !RTTRCONFIG.init())
        return 1;
    for(const char* d : {s25::folders::config, s25::folders::logs, s25::folders::mapsOwn, s25::folders::mapsPlayed, s25::folders::replays,
                         s25::folders::save, s25::folders::assetsUserOverrides, s25::folders::screenshots, s25::folders::playlists, s25::folders::addonPresets})
    {
        boost::system::error_code ec;
        bfs::create_directories(RTTRCONFIG.expandPath(d), ec);
    }
    LOG.setLogFilepath(RTTRCONFIG.expandPath(s25::folders::logs));
    LOG.open();
    srand(1);
    GameManager gm(LOG, SETTINGS, VIDEODRIVER, AUDIODRIVER, WINDOWMANAGER);
    setGlobalGameManager(&gm);
    libsiedler2::setAllocator(new GlAllocator());
    if(!gm.start())
        return 2;
    while(gm.run()) {}
    gm.stop();
    libsiedler2::setAllocator(nullptr);
    setGlobalGameManager(nullptr);
    return 0;
}
int main(int, char**)
{
    try { return run(); }
    catch(const std::exception& e) { printf("%s\n", e.what()); return 1; }
}
