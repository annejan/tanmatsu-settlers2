// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Debug builds play a script from the card, for tests without a person at
// the badge. /sd/settlers2/autotest.txt:
//   limit 300       seconds from the start of the engine, in the first line
//   sound           in the second line: with sound. Without it the test is
//                   silent, for nobody asked for it at that hour.
//   wait 5s         without a unit it is a number of pictures
//   shot menu       /sd/settlers2/shots/menu.bmp; without a name shot01.bmp
//   ...             the other commands are in s2_script.h
// The file becomes autotest.done before anything of it runs, so a crash does
// not play it again. When that fails, only the limit counts. At the end of
// the script the game stops the normal way, at the limit a task of its own
// leaves, whatever the game does.
//
// A debug build never stays on the badge for ever without a person there: the
// guard goes back to the launcher, where badgelink works, also when there is
// no script. A key or a mouse click ends the guard of a game without a script.

#include "s2_tanmatsu.h"

#ifndef S2_RELEASE

#include "s2_badge.h"
#include "s2_script.h"
#include "terr_dma.h"

#include "bsp/device.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tpk_audio.h"
#include "tpk_sdlog.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace {
const char TAG[] = "autotest";
const char source[] = S2_GAME_DIR "/autotest.txt";
const char done[] = S2_GAME_DIR "/autotest.done";
const char shots[] = S2_GAME_DIR "/shots";
constexpr unsigned defaultLimit = 300, longestLimit = 24 * 3600, shortestLimit = 10;
// After the limit: the time that a clean way out gets.
constexpr unsigned graceSeconds = 15;

S2Script* script;
int64_t started;
unsigned scriptLimit = 0; // seconds; 0: no script
std::atomic<esp_timer_handle_t> guard{nullptr};

// Starts the guard's time again.
void setGuard(unsigned seconds)
{
    const esp_timer_handle_t timer = guard;
    if(!timer)
        return;
    esp_timer_stop(timer);
    esp_timer_start_once(timer, seconds * 1000000ULL);
}

float seconds()
{
    return static_cast<float>(esp_timer_get_time() - started) / 1e6f;
}

// The highest priority but the BSP's and the crash log's: a task that runs
// for ever must not keep it off its core.
void limitTask(void* arg)
{
    vTaskDelay(pdMS_TO_TICKS(1000) * reinterpret_cast<uintptr_t>(arg));
    ESP_LOGW(TAG, "AUTOTEST limit reached after %.1f s", seconds());
    s2_tanmatsu_quit();
}

void startLimit(unsigned limit)
{
    setGuard(limit + graceSeconds);
    if(xTaskCreatePinnedToCore(limitTask, "s2-limit", 8192, reinterpret_cast<void*>(static_cast<uintptr_t>(limit)), 18,
                               nullptr, 1)
       != pdPASS)
        ESP_LOGE(TAG, "No task for the limit: the timer alone ends the test");
}

void save(const char* name)
{
    static unsigned number = 0;
    ++number;
    char path[96];
    if(*name != '\0')
        snprintf(path, sizeof(path), "%s/%.40s.bmp", shots, name);
    else
        snprintf(path, sizeof(path), "%s/shot%02u.bmp", shots, number);
    const bool ok = s2_video_save(path);
    ESP_LOGI(TAG, "AUTOTEST shot %s at %.1f s: %s", path, seconds(), ok ? "written" : "FAILED");
    tpk_sdlog_sync();
}

// "log terrain cpu", "log terrain wait" and "log terrain overlap" also choose how the terrain is copied, to compare them.
void note(const char* words)
{
    using terr::CopyMode;
    if(!strcmp(words, " terrain cpu"))
        terr::copyMode = CopyMode::Cpu;
    else if(!strcmp(words, " terrain wait"))
        terr::copyMode = CopyMode::Wait;
    else if(!strcmp(words, " terrain overlap"))
        terr::copyMode = CopyMode::Overlap;
    ESP_LOGI(TAG, "AUTOTEST log%.150s at %.1f s", words, seconds());
}
} // namespace

extern "C" void s2_autotest_guard(void)
{
    const esp_timer_create_args_t args = {.callback = [](void*) { bsp_device_restart_to_launcher(); },
                                          .arg = nullptr,
                                          .dispatch_method = ESP_TIMER_TASK,
                                          .name = "s2-guard",
                                          .skip_unhandled_events = false};
    esp_timer_handle_t timer = nullptr;
    if(esp_timer_create(&args, &timer) != ESP_OK)
        return;
    guard = timer;
    setGuard(defaultLimit);
}

void s2_autotest_alive()
{
    setGuard(defaultLimit);
}

void s2_autotest_person()
{
    if(scriptLimit != 0)
        return;
    const esp_timer_handle_t timer = guard.exchange(nullptr);
    if(!timer)
        return;
    esp_timer_stop(timer);
    ESP_LOGI(TAG, "A person plays: no time limit");
}

void s2_autotest_begin()
{
    started = esp_timer_get_time();
    if(scriptLimit != 0)
        startLimit(scriptLimit);
    else
        setGuard(defaultLimit);
}

extern "C" void s2_autotest_load(void)
{
    started = esp_timer_get_time();
    FILE* f = fopen(source, "rb");
    if(!f)
    {
        ESP_LOGI(TAG, "No autotest.txt: back to the launcher after %u s without a key", defaultLimit);
        return;
    }
    std::string text(16384, '\0');
    text.resize(fread(&text[0], 1, text.size(), f));
    fclose(f);

    unsigned long limit = defaultLimit;
    const size_t eol = std::min(text.find('\n'), text.size());
    if(text.compare(0, 6, "limit ") == 0)
    {
        limit = std::clamp<unsigned long>(strtoul(text.c_str() + 6, nullptr, 10), shortestLimit, longestLimit);
        text.erase(0, std::min(eol + 1, text.size()));
    }
    if(text.compare(0, 5, "sound") == 0)
        text.erase(0, std::min(text.find('\n'), text.size() - 1) + 1);
    else
        tpk_audio_set_volume(0); // the driver starts later and takes this volume
    scriptLimit = limit;
    remove(done); // FAT does not rename over a file
    if(rename(source, done) != 0 && remove(source) != 0)
    {
        ESP_LOGE(TAG, "AUTOTEST not run: %s cannot be renamed", source);
        return;
    }
    mkdir(shots, 0777);
    script = new S2Script;
    if(!script->parse(text))
        ESP_LOGE(TAG, "AUTOTEST does not know this command: %s", script->error().c_str());
    ESP_LOGI(TAG, "AUTOTEST start: %u steps, limit %lu s", (unsigned)script->size(), limit);
}

bool s2_autotest_step(S2Keys& keys)
{
    if(!script || script->step(esp_timer_get_time(), keys, save, note))
        return true;
    ESP_LOGI(TAG, "AUTOTEST done after %.1f s", seconds());
    tpk_sdlog_sync();
    return false;
}

#endif
