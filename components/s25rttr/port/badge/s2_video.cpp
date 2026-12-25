// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The engine's video driver on the badge: one mode of 800x480 in two RGB565
// pictures. The game draws into one while the task of tpk_display (core 1)
// turns the other onto the panel. The engine gets the picture to draw into
// through getMapPointer(), as an s2_picture (port/render/s2_picture.h).

#include "s2_badge.h"
#include "s2_keys.h"
#include "s2_picture.h"
#include "rd2d.h"

#include "audio/AudioTanmatsu.h"
#include "driver/VideoDriver.h"
#include "driver/VideoDriverLoaderInterface.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace {
const char TAG[] = "s2-video";
constexpr int width = 800, height = 480;

uint16_t* pictures[2];
int drawing = 0;               // the picture of the next frame
bool shown = false;            // the other one was given to the panel
bool panelReady = false;
s2_picture next{nullptr, width};
char errorText[256];
int64_t errorAt = 0;

bool showFps = false;
int fpsNow = 0, fpsCount = 0;
int64_t fpsSince = 0;

// Where the time of a picture goes. The marks come from the two wrapped
// functions below; the sleep of the engine's own frame limiter lies between
// the end of the drawing and the swap, and is in none of the parts.
bool cleared = false; // the engine began this picture with clearScreen()
int64_t gameFrom = 0, drawFrom = 0;
int64_t offeredAt[2];
// Sums since the last heartbeat, which reads them on another task.
std::atomic<uint32_t> made{0}, gameUs{0}, longestGameUs{0}, drawUs{0}, waitUs{0}, presentUs{0}, presentCount{0};
std::atomic<bool> parkWanted{false}, parked{false}; // s2_video_park_game()

// The panel must have let go of the picture before anything is drawn. Not
// at the swap: until the drawing begins, the game does its steps.
void waitForPicture()
{
    if(!panelReady || !tpk_display_picture_busy(pictures[drawing]))
        return;
    const int64_t from = esp_timer_get_time();
    // The task turns one picture in about 20 ms. A second means that it is
    // stuck: the stall detector shall see that, not a torn picture.
    while(tpk_display_picture_busy(pictures[drawing]))
        vTaskDelay(1);
    waitUs += static_cast<uint32_t>(esp_timer_get_time() - from);
}

#ifndef S2_RELEASE
// On the present task, after the picture was turned: only the time.
void turned(const uint16_t* picture, uint16_t*, size_t, size_t, int, void*)
{
    presentUs += static_cast<uint32_t>(esp_timer_get_time() - offeredAt[picture == pictures[1]]);
    ++presentCount;
}
#endif

// The frame rate in the corner, in a 3x5 font of one bit for each pixel.
void drawFps(uint16_t* picture)
{
    static const uint16_t digits[10] = {075557, 022222, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717};
    char text[8];
    const int length = std::min<int>(snprintf(text, sizeof(text), "%d", fpsNow), sizeof(text) - 1);
    constexpr int size = 3;
    for(int c = 0; c < length; ++c)
    {
        for(int y = 0; y < 5 * size; ++y)
        {
            uint16_t* line = picture + (4 + y) * width + 4 + c * 4 * size;
            for(int x = 0; x < 3 * size; ++x)
                line[x] = (digits[text[c] - '0'] >> (14 - (y / size * 3 + x / size))) & 1 ? 0xFFFF : 0;
        }
    }
}

class VideoTanmatsu final : public VideoDriver
{
public:
    explicit VideoTanmatsu(VideoDriverLoaderInterface* callback)
        : VideoDriver(callback), keys_(*callback, mouse_xy, width, height)
    {}

    const char* getName() const override { return "Tanmatsu"; }
    bool initialize() override { return initialized = true; }
    bool createScreen(const std::string& title, VideoMode newSize, DisplayMode displayMode) override;
    bool resizeScreen(VideoMode, DisplayMode) override { return true; } // there is one size
    void destroyScreen() override { s2_video_stop(); }
    bool swapBuffers() override;
    bool messageLoop() override;
    unsigned long getTickCount() const override { return static_cast<unsigned long>(esp_timer_get_time() / 1000); }
    OpenGL_Loader_Proc getLoaderFunction() const override { return nullptr; }
    std::vector<VideoMode> listVideoModes() const override { return {VideoMode(width, height)}; }
    void setMousePos(Position pos) override
    {
        mouse_xy.pos = Position(std::clamp(pos.x, 0, width - 1), std::clamp(pos.y, 0, height - 1));
        keys_.warped();
    }
    KeyEvent getModKeyState() const override { return keys_.modifiers(); }
    void* getMapPointer() const override { return &next; }
    void showErrorMessage(const std::string& title, const std::string& message) override;

private:
    S2Keys keys_;
};

bool VideoTanmatsu::createScreen(const std::string&, VideoMode, DisplayMode displayMode)
{
    if(!initialized)
        return false;
    if(!panelReady)
    {
        for(uint16_t*& p : pictures)
        {
            if(!p)
                p = tpk_display_alloc_buffer(width, height);
            if(!p)
            {
                ESP_LOGE(TAG, "No memory for the pictures");
                return false;
            }
        }
        const esp_err_t res = tpk_display_init(width, height);
        if(res != ESP_OK)
        {
            ESP_LOGE(TAG, "The display did not start: %s", esp_err_to_name(res));
            return false;
        }
#ifndef S2_RELEASE
        tpk_display_set_overlay(turned, nullptr);
#endif
        panelReady = true;
    }
    next.px = pictures[drawing];
    // The engine compares these with its settings: it gets back what it
    // asked for, but for the size.
    displayMode_ = displayMode;
    setNewSize(VideoMode(width, height), Extent(width, height));
    mouse_xy.pos = Position(width / 2, height / 2);
    return true;
}

bool VideoTanmatsu::swapBuffers()
{
    tpk_crashlog_progress();
    if(!panelReady)
        return false;
    waitForPicture();
    if(showFps)
        drawFps(pictures[drawing]);
    offeredAt[drawing] = esp_timer_get_time();
    tpk_display_present_async(pictures[drawing]);
    shown = true;
    drawing ^= 1;
    next.px = pictures[drawing];
    // GameClient::skipGF() draws and swaps without clearScreen(): nobody
    // would wait before the next picture then.
    if(!cleared)
        waitForPicture();
    cleared = false;

    ++made;
    ++fpsCount;
    const int64_t now = esp_timer_get_time();
    if(now - fpsSince >= 1000000)
    {
        fpsNow = static_cast<int>((fpsCount * 1000000LL + 500000) / (now - fpsSince));
        fpsCount = 0;
        fpsSince = now;
    }
#ifndef S2_RELEASE
    s2_probe_memory();
#endif
    return true;
}

bool VideoTanmatsu::messageLoop()
{
    tpk_crashlog_progress();
    bool goOn = s2_input_pump(keys_);
#ifndef S2_RELEASE
    goOn = s2_autotest_step(keys_) && goOn;
#endif
    AudioTanmatsu::poll();
    gameFrom = esp_timer_get_time();
    return goOn;
}

void VideoTanmatsu::showErrorMessage(const std::string& title, const std::string& message)
{
    ESP_LOGE(TAG, "%s: %s", title.c_str(), message.c_str());
    snprintf(errorText, sizeof(errorText), "%s\n\n%s", title.c_str(), message.c_str());
    errorAt = esp_timer_get_time();
}
} // namespace

IVideoDriver* CreateVideoInstance(VideoDriverLoaderInterface* CallBack)
{
    return new VideoTanmatsu(CallBack);
}

void FreeVideoInstance(IVideoDriver* driver)
{
    delete driver;
}

// GameManager::run() calls these two around the drawing (main/CMakeLists.txt
// has the --wrap options). A change of the desktop clears the screen again.
extern "C" void __real__ZN18VideoDriverWrapper11clearScreenEv(void* self);
extern "C" void __wrap__ZN18VideoDriverWrapper11clearScreenEv(void* self)
{
    if(gameFrom != 0)
    {
        const auto us = static_cast<uint32_t>(esp_timer_get_time() - gameFrom);
        gameUs += us;
        longestGameUs = std::max(longestGameUs.load(), us);
        gameFrom = 0;
    }
    waitForPicture();
    if(!cleared)
        drawFrom = esp_timer_get_time();
    cleared = true;
    __real__ZN18VideoDriverWrapper11clearScreenEv(self);
}

extern "C" void __real__ZN18VideoDriverWrapper11swapBuffersEv(void* self);
extern "C" void __wrap__ZN18VideoDriverWrapper11swapBuffersEv(void* self)
{
    rd_finish(); // here, so that the wait for it counts as drawing
    if(cleared)
        drawUs += static_cast<uint32_t>(esp_timer_get_time() - drawFrom);
    if(parkWanted)
    {
        parked = true;
        for(;;)
            vTaskDelay(portMAX_DELAY);
    }
    __real__ZN18VideoDriverWrapper11swapBuffersEv(self);
}

void s2_video_take_stats(S2FrameStats* out)
{
    const uint32_t n = std::max<uint32_t>(out->made = made.exchange(0), 1);
    out->gameUs = gameUs.exchange(0) / n;
    out->drawUs = drawUs.exchange(0) / n;
    out->waitUs = waitUs.exchange(0) / n;
    out->longestGameUs = longestGameUs.exchange(0);
    out->presentUs = presentUs.exchange(0) / std::max<uint32_t>(presentCount.exchange(0), 1);
}

void s2_video_toggle_fps()
{
    showFps = !showFps;
}

const char* s2_video_error()
{
    return esp_timer_get_time() - errorAt < 10000000 ? errorText : "";
}

void s2_video_park_game()
{
    parkWanted = true;
    for(int i = 0; i < 100 && !parked; ++i)
        vTaskDelay(pdMS_TO_TICKS(10));
    if(!parked)
        ESP_LOGW(TAG, "The game did not stop drawing in a second");
}

void s2_video_stop()
{
    if(panelReady && !tpk_display_present_wait_ms(500))
        ESP_LOGW(TAG, "The last picture did not finish in 500 ms");
}

void s2_video_free()
{
    // Waits for the copy of the terrain, which an exception can leave behind
    rd_set_picture(nullptr, 0, 0, 0);
    // A picture that the panel still reads stays.
    for(uint16_t*& p : pictures)
    {
        if(p && !tpk_display_picture_busy(p))
        {
            heap_caps_free(p);
            p = nullptr;
        }
    }
    panelReady = shown = false;
}

bool s2_video_save(const char* path)
{
    if(!shown)
        return false;
    // The header is filled up to a sector: the card then takes the pixels in
    // one piece, straight from the picture.
    static const uint32_t masks[3] = {0xF800, 0x07E0, 0x001F};
    constexpr uint32_t offset = 512, bytes = width * height * 2;
    static uint8_t header[offset];
    std::memset(header, 0, sizeof(header));
    const auto put = [](unsigned at, uint32_t value, unsigned size) { std::memcpy(header + at, &value, size); };
    header[0] = 'B';
    header[1] = 'M';
    put(2, offset + bytes, 4);
    put(10, offset, 4);
    put(14, 40, 4);
    put(18, width, 4);
    put(22, static_cast<uint32_t>(-height), 4); // the first line is the top one
    put(26, 1, 2);
    put(28, 16, 2);
    put(30, 3, 4); // the colours have masks
    put(34, bytes, 4);
    std::memcpy(header + 54, masks, sizeof(masks));

    const int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if(file < 0)
        return false;
    const bool ok = write(file, header, sizeof(header)) == static_cast<ssize_t>(sizeof(header))
                    && write(file, pictures[drawing ^ 1], bytes) == static_cast<ssize_t>(bytes);
    return close(file) == 0 && ok;
}
