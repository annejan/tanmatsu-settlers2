// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The unattended test on the PC: the file on the card, its limit, and what
// is left of it. The "badge" of this test runs a second in a millisecond.

#include "s2_tanmatsu.h"
#undef S2_GAME_DIR
#define S2_GAME_DIR "card"
#include "../s2_autotest.cpp"
terr::CopyMode terr::copyMode; // from terr_dma.cpp

#include "../s2_keys.h"
#include "driver/VideoDriverLoaderInterface.h"
#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>

namespace {
int failures = 0;
#define CHECK(x) ((x) ? void() : (void)(++failures, fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x)))

int soundVolume = 100;
std::atomic<int> quits{0}, tasks{0}, shotsTaken{0};
std::atomic<uint64_t> timerUs{0};
bool renamedFirst = false;

bool there(const char* path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

struct Engine final : VideoDriverLoaderInterface
{
    int keys = 0;
    void msgLeftDown(MouseCoords) override {}
    void msgLeftUp(MouseCoords) override {}
    void msgRightDown(const MouseCoords&) override {}
    void msgRightUp(const MouseCoords&) override {}
    void msgMiddleDown(const MouseCoords&) override {}
    void msgMiddleUp(const MouseCoords&) override {}
    void msgWheelUp(const MouseCoords&) override {}
    void msgWheelDown(const MouseCoords&) override {}
    void msgMouseMove(const MouseCoords&) override {}
    void msgKeyDown(const KeyEvent&) override
    {
        ++keys;
        renamedFirst = !there("card/autotest.txt") && there("card/autotest.done");
    }
    void windowResized() override {}
};

void run(const char* text)
{
    script = nullptr;
    quits = tasks = shotsTaken = 0;
    timerUs = 0;
    if(text)
        std::ofstream("card/autotest.txt") << text;
    guard = nullptr;
    scriptLimit = 0;
    s2_autotest_guard();
    CHECK(timerUs == 300000000ULL);
    s2_autotest_load();
    CHECK(tasks == 0); // the script's limit waits for the files
    s2_autotest_begin();
}
} // namespace

extern "C" {
int64_t esp_timer_get_time(void)
{
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count() * 1000;
}
void vTaskDelay(TickType_t ticks)
{
    std::this_thread::sleep_for(std::chrono::microseconds(ticks));
}
int xTaskCreatePinnedToCore(void (*task)(void*), const char*, uint32_t, void* arg, int, TaskHandle_t*, int)
{
    ++tasks;
    std::thread(task, arg).detach();
    return pdPASS;
}
int esp_timer_create(const esp_timer_create_args_t*, esp_timer_handle_t* timer)
{
    static char any;
    *timer = reinterpret_cast<esp_timer_handle_t>(&any);
    return ESP_OK;
}
int esp_timer_start_once(esp_timer_handle_t, uint64_t us)
{
    timerUs = us;
    return ESP_OK;
}
int esp_timer_stop(esp_timer_handle_t)
{
    timerUs = 0;
    return ESP_OK;
}
void tpk_sdlog_sync(void) {}
void tpk_audio_set_volume(int percent)
{
    soundVolume = percent;
}
void s2_tanmatsu_quit(void)
{
    ++quits;
}
void bsp_device_restart_to_launcher(void) {}
}
bool s2_video_save(const char* path)
{
    ++shotsTaken;
    CHECK(std::string(path) == (shotsTaken == 1 ? "card/shots/menu.bmp" : "card/shots/shot02.bmp"));
    return true;
}

int main()
{
    const int made = system("rm -rf card && mkdir card");
    CHECK(made == 0);
    Engine e;
    MouseCoords mouse(400, 240);
    S2Keys keys(e, mouse, 800, 480);

    // No file: a normal game. The guard waits for a person.
    run(nullptr);
    CHECK(tasks == 0 && timerUs == 300000000ULL && !there("card/shots"));
    CHECK(s2_autotest_step(keys));
    s2_autotest_person();
    CHECK(timerUs == 0 && soundVolume == 100);
    s2_autotest_alive(); // must not bring it back
    s2_autotest_person();
    CHECK(timerUs == 0);

    // The whole script, long before the limit
    run("limit 2000\r\nkey a\r\nshot menu\r\nshot\r\nwait 3s\r\nkey b\r\nquit\r\n");
    CHECK(there("card/autotest.done") && !there("card/autotest.txt") && there("card/shots"));
    CHECK(tasks == 1 && timerUs == 2015000000ULL);
    s2_autotest_person(); // a key does not end the limit of a script
    CHECK(timerUs == 2015000000ULL);
    int pictures = 0;
    while(s2_autotest_step(keys) && ++pictures < 100000)
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    CHECK(e.keys == 2 && shotsTaken == 2 && renamedFirst && quits == 0);
    CHECK(!s2_autotest_step(keys));

    // The game hangs: nobody calls the script, and the limit leaves
    run("limit 20\nkey a\n");
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    CHECK(quits == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(quits == 1);

    CHECK(soundVolume == 0);
    soundVolume = 100;
    run("limit 20\nsound\nkey a\n");
    CHECK(soundVolume == 100 && script->size() == 1);
    run("limit 20\nsound");
    CHECK(soundVolume == 100 && script->size() == 0);

    // Without a limit, with a bad one, and with a bad command there is one
    run("key a\nnonsense\n");
    CHECK(timerUs == 315000000ULL && script->size() == 1);
    run("limit x\n");
    CHECK(timerUs == 25000000ULL);
    run("limit 99999999999\n");
    CHECK(timerUs == 86415000000ULL);
    run("");
    CHECK(timerUs == 315000000ULL && !s2_autotest_step(keys));

    printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
    fflush(stdout);
    _Exit(failures != 0); // the limits of the other runs still wait
}
