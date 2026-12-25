// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The start-up of libs/s25client/s25client.cpp without its program options, signal handlers, file migration and
// crash upload. The badge has its own crash log (tpk_crashlog).
#include "s2_engine.h"
#include "GameManager.h"
#include "RTTR_Version.h"
#include "RttrConfig.h"
#include "Savegame.h"
#include "Settings.h"
#include "WindowManager.h"
#include "drivers/AudioDriverWrapper.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "ogl/glAllocator.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/BinaryFile.h"
#include "s25util/FileWriter.h"
#include "s25util/LocaleHelper.h"
#include "s25util/Log.h"
#include <boost/filesystem/directory.hpp>
#include <boost/filesystem/operations.hpp>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef ESP_PLATFORM
#    include "esp_random.h"
#else
#    include "QuickStartGame.h"
#    include <ctime>
#endif

namespace bfs = boost::filesystem;

namespace {

std::string lastError; // NOLINT(cert-err58-cpp)

/// Keeps the message for the screen and writes it to the log and to the console
int fail(int code, const std::string& text)
{
    lastError = text;
    try
    {
        LOG.write("ERROR: %1%\n", LOG.getFileWriter() ? LogTarget::FileAndStderr : LogTarget::Stderr) % text;
    } catch(const std::exception&)
    { // No log: the caller still gets the text
    }
    return code;
}

void setEnvironment()
{
    // The engine takes the player's name from USER, and Boost the folder for temporary files from TMPDIR. Both throw
    // when there is none, and the badge has no environment at all.
    const std::string user = RTTRCONFIG.expandPath(s25::folders::config).string();
    setenv("HOME", user.c_str(), 0);
    setenv("USER", "Player", 0);
    setenv("TMPDIR", (user + "/tmp").c_str(), 1);
}

void makeFolders()
{
    for(const char* folder :
        {s25::folders::config, s25::folders::logs, s25::folders::mapsOwn, s25::folders::mapsPlayed, s25::folders::save,
         s25::folders::assetsUserOverrides, s25::folders::screenshots, s25::folders::playlists, s25::folders::addonPresets,
         "<RTTR_USERDATA>/tmp"})
    {
        const bfs::path path = RTTRCONFIG.expandPath(folder);
        boost::system::error_code ec;
        bfs::create_directories(path, ec);
        if(ec)
            throw std::runtime_error("Could not make the folder " + path.string() + ": " + ec.message());
    }
}

/// Reads the header and compares the length of the game's data with the size of the file
bool isCompleteSave(const bfs::path& path)
{
    try
    {
        Savegame save;
        BinaryFile file;
        if(!file.open(path, OpenFileMode::Read) || !save.load(file, SaveGameDataToLoad::HeaderAndSettings))
            return false;
        if(file.readUnsignedInt() != 1u) // compressed: this port writes nothing else
            return false;
        file.readUnsignedInt();
        const unsigned long length = file.readUnsignedInt(), start = file.tell();
        file.seek(0, SEEK_END);
        return length != 0 && file.tell() == start + length;
    } catch(const std::exception&)
    {
        return false;
    }
}

/// Savegame::save writes to *.sav.tmp, removes the old file and renames, because FAT cannot rename over a file. When the
/// power goes between the last two, only the complete *.sav.tmp is left: it gets its name here. With a *.sav beside it, it
/// is half a file and goes. A new name that was cut off while writing goes too.
void finishSaves()
{
    const std::string end = ".sav.tmp";
    boost::system::error_code ec;
    std::vector<bfs::path> found;
    for(bfs::directory_iterator it(RTTRCONFIG.expandPath(s25::folders::save), ec), last; !ec && it != last; it.increment(ec))
    {
        const std::string name = it->path().filename().string();
        if(name.size() > end.size() && name.compare(name.size() - end.size(), end.size(), end) == 0)
            found.push_back(it->path());
    }
    for(const bfs::path& path : found)
    {
        bfs::path save = path;
        save.replace_extension();
        if(bfs::exists(save, ec) || !isCompleteSave(path))
            bfs::remove(path, ec);
        else
            bfs::rename(path, save, ec);
    }
}

/// This run's log and the one before it. Upstream starts a file with the date in its name each time, and the badge
/// often does not know the date.
std::shared_ptr<FileWriter> openLog()
{
    const bfs::path folder = RTTRCONFIG.expandPath(s25::folders::logs);
    const bfs::path log = folder / "settlers2.log", old = folder / "settlers2.old.log";
    boost::system::error_code ec;
    bfs::remove(old, ec); // FAT cannot rename over a file
    bfs::rename(log, old, ec);
    LOG.setWriter(new FileWriter(log), LogTarget::File);
    LOG.write("%1% %2%-%3%\n") % rttr::version::getTitle() % rttr::version::getVersion() % rttr::version::getRevision();
    return std::static_pointer_cast<FileWriter>(LOG.getFileWriter());
}

/// The settings of the first start, in place of upstream's
void makeFirstSettings()
{
    boost::system::error_code ec;
    if(bfs::exists(RTTRCONFIG.expandPath(s25::resources::config), ec))
        return;
    SETTINGS.global.submitDebugData = SubmitDebugData::AlwaysAsk; // Upstream's crash upload is not in this build
    SETTINGS.global.useUPNP = false;
    SETTINGS.video.windowedSize = SETTINGS.video.fullscreenSize = VideoMode(800, 480);
    SETTINGS.video.displayMode = DisplayMode::Windowed;
    SETTINGS.video.displayMode.resizeable = false;
    SETTINGS.video.framerate = 30;
    SETTINGS.video.guiScale = 100;
    SETTINGS.language.language = "en_GB";
    // Upstream starts without music, and its volumes (30 and 75 of 255) are too low for the badge's speaker
    SETTINGS.sound.musicEnabled = true;
    SETTINGS.sound.musicVolume = 120;
    SETTINGS.sound.effectsVolume = 160;
    SETTINGS.save();
}

unsigned randomSeed()
{
#ifdef ESP_PLATFORM
    return esp_random();
#else
    return static_cast<unsigned>(std::time(nullptr));
#endif
}

#ifdef S2_HOST
/// For tests: S2_MAP=<map or savegame> starts it at once, S2_AI=<number> with that many computer players and no human
bool startMapOfEnvironment()
{
    const char* map = std::getenv("S2_MAP");
    if(!map)
        return true;
    const char* ai = std::getenv("S2_AI");
    return quickStartGame(map, std::vector<std::string>(ai ? std::strtoul(ai, nullptr, 10) : 0, "aijh"));
}
#endif

/// The engine reaches its GameManager through a global pointer
struct GlobalGameManager : GameManager
{
    GlobalGameManager() : GameManager(LOG, SETTINGS, VIDEODRIVER, AUDIODRIVER, WINDOWMANAGER) { setGlobalGameManager(this); }
    ~GlobalGameManager() { setGlobalGameManager(nullptr); }
};

int run()
{
    if(!LocaleHelper::init() || !RTTRCONFIG.init())
        return fail(1, "The folder of the game was not found.");
    setEnvironment();
    makeFolders();
    finishSaves();
    const std::shared_ptr<FileWriter> log = openLog();
    makeFirstSettings();
    srand(randomSeed()); // Only for looks: the game's own random numbers come from the server

    GlobalGameManager gameManager;
    libsiedler2::setAllocator(new GlAllocator());
    if(!gameManager.start())
        return fail(2, "The engine did not start. The reason is in the log.");
#ifdef S2_HOST
    if(!startMapOfEnvironment())
        return fail(2, "The map of S2_MAP did not start.");
#endif
    while(gameManager.run())
        log->tick();
    gameManager.stop();
    libsiedler2::setAllocator(nullptr);
    log->flush();
    return 0;
}

} // namespace

int s2_engine_main(void)
{
    try
    {
        return run();
    } catch(const std::exception& e)
    {
        return fail(3, std::string("The game stopped: ") + e.what());
    } catch(...)
    {
        return fail(3, "The game stopped: unknown exception");
    }
}

const char* s2_engine_error(void)
{
    return lastError.c_str();
}

// bzip2 without stdio (BZ_NO_STDIO) calls this when its own tests find a bug. It is in this file because libbzip2.a
// comes after the engine's library in the link: the linker must have this object already.
extern "C" void bz_internal_error(int code)
{
    std::fprintf(stderr, "bzip2: internal error %d\n", code);
    std::abort();
}
