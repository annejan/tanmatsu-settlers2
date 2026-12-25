// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Starts the game on a task of its own, watches it, and gives it a way out:
// the game's end, exit() and the power button go back to the launcher.
// From tanmatsu-homm2's fh_tanmatsu.cpp (f7dba7e).

#include "s2_tanmatsu.h"
#include "s2_badge.h"

#include "audio/AudioTanmatsu.h"
#include "s2_engine.h"
#include "terr_dma.h"
#include "unpack.h"
extern "C" {
#include "badge_hid_host.h" // has no C++ guard
}
#include "bsp/device.h"
#include "bsp/power.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pthread.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "tpk_audio.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_profiler.h"
#include "tpk_sdlog.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <mutex>
#include <streambuf>
#include <string>
#include <sys/stat.h>

namespace {
const char TAG[] = "settlers2";

// In PSRAM. The heartbeat logs what is left of it.
constexpr uint32_t gameStackSize = 128 * 1024;
// Cleaning up writes files and stops USB on this stack.
constexpr uint32_t leaveStackSize = 8192;
constexpr uint64_t quitTimeoutUs = 10000000;

std::atomic<TaskHandle_t> gameTask{nullptr};
s2_fatal_fn showFatal;
std::atomic<TaskHandle_t> probing{nullptr}; // the task that tries sizes, see s2_probe_memory()

// A failed allocation is logged at once, at most 5 lines a second.
void allocFailed(size_t size, uint32_t caps, const char* function)
{
    if(probing != nullptr && probing == xTaskGetCurrentTaskHandle())
        return;
    static int64_t windowUs;
    static int lines;
    const int64_t now = esp_timer_get_time();
    if(now - windowUs > 1000000)
    {
        windowUs = now;
        lines = 0;
    }
    if(++lines > 5)
        return;
    ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free, PSRAM %u free",
             (unsigned)size, (unsigned)caps, function ? function : "?",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

// Stops everything that shows, plays or reads input. A restart while I2S
// plays can leave the badge on a light-blue screen.
void stopAll()
{
    s2_audio_shutdown();
    s2_video_stop();
    s2_input_stop();
}

// Game task only: the player reads why the game cannot go on.
[[noreturn]] void fatal(const char* text)
{
    tpk_crashlog_pause(true);
    tpk_sdlog_flush();
    stopAll();
    s2_video_free();
    showFatal(text);
    s2_tanmatsu_quit();
    for(;;) {}
}

bool exists(const char* path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

void unpackProgress(const char* name, unsigned percent)
{
    tpk_crashlog_progress();
    static int64_t last = 0;
    const int64_t now = esp_timer_get_time();
    if(now - last < 250000 && percent < 100)
        return;
    last = now;
#ifndef S2_RELEASE
    s2_autotest_alive();
#endif
    s2_screen_progress("Unpacking the game's files. This is done once and takes some minutes.", name, percent);
}

// The archives first: they can hold the files that the check looks for.
void prepareFiles()
{
    const int unpacked = s2_unpack_archives(S2_GAME_DIR, unpackProgress);
    if(unpacked < 0)
    {
        static char text[320];
        snprintf(text, sizeof(text),
                 "The files on the SD card could not be unpacked:\n%s\n\n"
                 "Is there enough free space on the card? The next start tries it again.",
                 s2_unpack_error());
        fatal(text);
    }
    if(unpacked > 0)
    {
        ESP_LOGI(TAG, "Unpacked %d archives", unpacked);
        s2_screen_show("Loading...", "Power button: leave the game");
    }
    if(!exists(S2_GAME_DIR "/S2/DATA/RESOURCE.DAT") || !exists(S2_GAME_DIR "/S2/GFX/PALETTE/PAL5.BBM"))
        fatal("Game data not found.\n\n"
              "Copy the folders DATA and GFX of an installed The Settlers II Gold "
              "(the GOG release works) to the folder\n" S2_FOLDER "/S2\non the SD card.");
    if(!exists(S2_GAME_DIR "/RTTR/gamedata"))
        fatal("The files of Return to the Roots are missing:\n" S2_FOLDER "/RTTR\n\n"
              "Make rttr.tgz with tools/make-data.py, as the README of this app says, "
              "and copy it to the folder\n" S2_FOLDER);
    s2_screen_end();
}

#ifndef S2_RELEASE
// Collects a line of the engine's console output and gives it to ESP_LOG,
// which the log on the card follows.
class LogBuffer final : public std::streambuf
{
protected:
    int_type overflow(const int_type c) override
    {
        const std::lock_guard<std::mutex> lock(lock_);
        if(c == '\n' || used_ == sizeof(line_) - 1)
        {
            line_[used_] = '\0';
            if(used_ > 0)
                ESP_LOGI("rttr", "%s", line_);
            used_ = 0;
        }
        if(c != traits_type::eof() && c != '\r' && c != '\n')
            line_[used_++] = static_cast<char>(c);
        return traits_type::not_eof(c);
    }

private:
    std::mutex lock_;
    char line_[200];
    size_t used_ = 0;
};

std::atomic<bool> probeWanted{false};
std::atomic<uint32_t> largestPsram{0};
// The heap's own lowest values. s2_probe_memory() takes nearly all of the
// PSRAM for a moment, so it reads them before and starts them again after.
std::atomic<uint32_t> lowestPsram{UINT32_MAX}, lowestInternal{UINT32_MAX};

void readLowest()
{
    lowestPsram = std::min<uint32_t>(lowestPsram, heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
    lowestInternal = std::min<uint32_t>(lowestInternal, heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
}

// Every 10 seconds, in two lines: the log takes 255 characters a line.
void heartbeatTask(void*)
{
    uint32_t lastShown = 0;
    int64_t last = esp_timer_get_time();
    // The internal RAM has few blocks, for malloc() does not use it. When the
    // walk over them takes long all the same, it stops: it holds the lock.
    bool walk = true;
    for(;;)
    {
        probeWanted = true;
        vTaskDelay(pdMS_TO_TICKS(10000));
        const int64_t now = esp_timer_get_time();
        const float seconds = static_cast<float>(now - last) / 1e6f;
        last = now;
        tpk_display_stats_t shown;
        tpk_display_get_stats(&shown);
        S2FrameStats f;
        s2_video_take_stats(&f);
        S2AudioStats a;
        s2_audio_take_stats(&a);
        ESP_LOGI(TAG,
                 "alive: %.1f pictures/s made, %.1f shown; ms a picture: game %.1f (longest %u), draw %.1f, wait %.1f, "
                 "present %.1f; ms a second: mix %.1f, music %.1f; %u voices",
                 f.made / seconds, (shown.presented - lastShown) / seconds, f.gameUs / 1e3f,
                 (unsigned)(f.longestGameUs / 1000), f.drawUs / 1e3f, f.waitUs / 1e3f, f.presentUs / 1e3f,
                 a.mixUs / 1e3f / seconds, a.musicUs / 1e3f / seconds, a.mostVoices);
        lastShown = shown.presented;
        const terr::Stats t = terr::takeStats();
        if(const uint32_t n = t.frames)
            ESP_LOGI(TAG,
                     "alive: terrain, ms a picture: copy by DMA %.1f, waited for it %.1f, copy by CPU %.1f, blocks %.1f; "
                     "%u of %u copies by DMA, %.1f blocks a picture",
                     t.dmaUs / 1e3f / n, t.waitUs / 1e3f / n, t.cpuUs / 1e3f / n, t.refreshUs / 1e3f / n,
                     (unsigned)t.dmaCopies, (unsigned)n, static_cast<float>(t.blocks) / n);
        size_t block = 0;
        if(walk)
        {
            const int64_t from = esp_timer_get_time();
            block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            walk = esp_timer_get_time() - from < 500;
        }
        ESP_LOGI(TAG, "alive: internal %u free (block %u, lowest %u), PSRAM %u free (block %u, lowest %u); stack left: game %u, music %u",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)block,
                 (unsigned)lowestInternal.load(),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)largestPsram.load(),
                 (unsigned)lowestPsram.load(),
                 gameTask != nullptr ? (unsigned)uxTaskGetStackHighWaterMark(gameTask) : 0u, a.musicStackLeft);
        tpk_sdlog_sync();
    }
}
#endif

void gameMain(void*)
{
    gameTask = xTaskGetCurrentTaskHandle();
    // The engine's std::threads, if there are any: a stack in PSRAM on the
    // second core. ESP-IDF keeps this setting for each task, so it is made
    // here, in the task that starts them. The default is 3 KB of internal RAM.
    esp_pthread_cfg_t cfg = esp_pthread_get_default_config();
    cfg.stack_size = 64 * 1024;
    cfg.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    cfg.pin_to_core = 1;
    cfg.prio = 4;
    cfg.inherit_cfg = true;
    esp_pthread_set_cfg(&cfg);

    prepareFiles();

#ifndef S2_RELEASE
    s2_autotest_begin();
    static LogBuffer logBuffer;
    std::cout.rdbuf(&logBuffer);
    std::cerr.rdbuf(&logBuffer);
    std::clog.rdbuf(&logBuffer);
    tpk_profiler_start(gameTask, 0); // the last minute, for port-kit/tools/profile_report.py
#endif
    ESP_LOGI(TAG, "Starting the engine: PSRAM %u free", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    tpk_sdlog_flush();
    const int result = s2_engine_main();
    ESP_LOGI(TAG, "The engine ended with %d", result);

    // A missing file ends the engine the normal way, after a message box
    // that this driver cannot show.
    static char text[512];
    if(*s2_video_error() != '\0')
        snprintf(text, sizeof(text), "%s", s2_video_error());
    else if(result != 0)
        snprintf(text, sizeof(text), "%s", s2_engine_error());
    if(text[0] != '\0')
        fatal(text);
    s2_tanmatsu_quit();
}

void leaveMain(void*)
{
    s2_tanmatsu_quit();
}
} // namespace

extern "C" void s2_tanmatsu_start(s2_fatal_fn fatalMessage)
{
    showFatal = fatalMessage;
    heap_caps_register_failed_alloc_callback(allocFailed);
    s2_input_start();

    // The game task last: it has this core for itself from then on.
#ifndef S2_RELEASE
    xTaskCreatePinnedToCore(heartbeatTask, "s2-heartbeat", 6144, nullptr, 2, nullptr, 1);
#endif
    tpk_crashlog_watch();
    if(xTaskCreatePinnedToCoreWithCaps(gameMain, "s2-game", gameStackSize, nullptr, 5, nullptr, 0,
                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
       != pdPASS)
    {
        tpk_crashlog_pause(true);
        s2_input_stop();
        showFatal("Not enough memory to start the game.");
    }
}

#ifndef S2_RELEASE
void s2_probe_memory()
{
    if(!probeWanted.exchange(false))
        return;
    // ESP-IDF finds the largest block with a walk over the whole heap, which
    // stops both cores for so long that the panel blinks. A request for a
    // size takes a few microseconds.
    readLowest();
    probing = xTaskGetCurrentTaskHandle();
    size_t low = 0, high = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    while(high - low > 64 * 1024)
    {
        const size_t size = low + (high - low) / 2;
        void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        heap_caps_free(p);
        (p ? low : high) = size;
    }
    heap_caps_monitor_local_minimum_free_size_start(); // the lowest values start again from here
    probing = nullptr;
    largestPsram = low;
}
#endif

void s2_leave_now()
{
    ESP_LOGW(TAG, "Leaving without the game");
    if(xTaskCreatePinnedToCore(leaveMain, "s2-leave", leaveStackSize, nullptr, 7, nullptr, 1) != pdPASS)
        bsp_device_restart_to_launcher();
}

extern "C" void s2_tanmatsu_quit(void)
{
    // The game that stops, the power button and the test's time limit can
    // all get here.
    static std::atomic_flag quitting = ATOMIC_FLAG_INIT;
    if(quitting.test_and_set())
    {
        for(;;)
            vTaskDelay(portMAX_DELAY);
    }
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Quitting to the launcher");
    const esp_timer_create_args_t args = {.callback = [](void*) { bsp_device_restart_to_launcher(); },
                                          .arg = nullptr,
                                          .dispatch_method = ESP_TIMER_TASK,
                                          .name = "s2-quit",
                                          .skip_unhandled_events = false};
    esp_timer_handle_t timer = nullptr;
    if(esp_timer_create(&args, &timer) == ESP_OK)
        esp_timer_start_once(timer, quitTimeoutUs);
    // The log first: what follows can hang.
    tpk_sdlog_flush();
#ifndef S2_RELEASE
    tpk_profiler_stop(S2_GAME_DIR "/settlers2-profile.bin");
#endif
    // A game that goes on drawing during the restart keeps the PPA and the DMA busy.
    if(gameTask != nullptr && gameTask != xTaskGetCurrentTaskHandle())
        s2_video_park_game();
    stopAll();
    if(badge_hid_deinit() == ESP_OK)
        bsp_power_set_usb_host_boost_enabled(false);
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
    for(;;)
        vTaskDelay(portMAX_DELAY);
}

// exit() from anywhere in the engine goes back to the launcher.
extern "C" [[noreturn]] void __wrap_exit(int status)
{
    ESP_LOGI(TAG, "exit(%d)", status);
    s2_tanmatsu_quit();
    for(;;) {}
}
