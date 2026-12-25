// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Input, test script, video driver and text screens on the PC, with a fake
// panel that holds each picture for 20 ms. run.sh builds and starts it.

#include "../s2_badge.h"
#include "../s2_keys.h"
#include "../s2_script.h"
#include "audio/AudioTanmatsu.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "driver/VideoDriver.h"
#include "driver/VideoDriverLoaderInterface.h"
#include "s2_picture.h"
#include "s2_tanmatsu.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
int failures = 0;
#define CHECK(x) ((x) ? void() : (void)(++failures, fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x)))

struct Engine final : VideoDriverLoaderInterface
{
    std::string log;
    Position last{-1, -1};
    void add(const char* what) { log += std::string(log.empty() ? "" : " ") + what; }
    std::string take()
    {
        std::string s;
        s.swap(log);
        return s;
    }
    void msgLeftDown(MouseCoords) override { add("L+"); }
    void msgLeftUp(MouseCoords) override { add("L-"); }
    void msgRightDown(const MouseCoords&) override { add("R+"); }
    void msgRightUp(const MouseCoords&) override { add("R-"); }
    void msgMiddleDown(const MouseCoords&) override { add("M+"); }
    void msgMiddleUp(const MouseCoords&) override { add("M-"); }
    void msgWheelUp(const MouseCoords&) override { add("W+"); }
    void msgWheelDown(const MouseCoords&) override { add("W-"); }
    void msgMouseMove(const MouseCoords& mc) override { last = mc.pos; }
    void msgKeyDown(const KeyEvent& ke) override
    {
        std::string s = std::string(ke.alt ? "a" : "") + (ke.ctrl ? "c" : "") + (ke.shift ? "s" : "");
        s += ke.kt == KeyType::Char ? std::string("'") + static_cast<char>(ke.c) + "'" : "#" + std::to_string(int(ke.kt));
        add(s.c_str());
    }
    void windowResized() override {}
};

std::string id(KeyType kt)
{
    return "#" + std::to_string(int(kt));
}
constexpr uint32_t up = BSP_INPUT_SCANCODE_RELEASE_MODIFIER;

void testKeys()
{
    Engine e;
    MouseCoords mouse(400, 240);
    S2Keys keys(e, mouse, 800, 480);
    const auto tap = [&](uint32_t code) {
        keys.scancode(code, 0);
        keys.scancode(code | up, 0);
        return e.take();
    };
    // Every key of the badge's three rows, plain and with Shift
    std::string plain, shifted;
    for(uint32_t code = 0x02; code <= 0x35; ++code)
    {
        if(code == 0x0E || code == 0x0F || code == 0x1C || code == 0x1D || code == 0x2A)
            continue;
        const std::string s = tap(code);
        CHECK(s.size() == 3);
        plain += s.size() == 3 ? s[1] : '!';
        keys.scancode(BSP_INPUT_SCANCODE_LEFTSHIFT, 0);
        e.take();
        const std::string t = tap(code);
        keys.scancode(BSP_INPUT_SCANCODE_LEFTSHIFT | up, 0);
        CHECK(t.size() == 4 && t[0] == 's');
        shifted += t.size() == 4 ? t[2] : '!';
    }
    CHECK(plain == "1234567890-=qwertyuiop[]asdfghjkl;'`\\zxcvbnm,./");
    CHECK(shifted == "!@#$%^&*()_+QWERTYUIOP{}ASDFGHJKL:\"~|ZXCVBNM<>?");
    CHECK(tap(BSP_INPUT_SCANCODE_SPACE).empty());
    keys.middleSpace(true, 0);
    keys.middleSpace(false, 0);
    CHECK(e.take() == "' '");
    CHECK(tap(BSP_INPUT_SCANCODE_ENTER) == id(KeyType::Return));
    CHECK(tap(BSP_INPUT_SCANCODE_ESC) == id(KeyType::Escape));
    CHECK(tap(BSP_INPUT_SCANCODE_F5) == id(KeyType::F12));
    CHECK(tap(BSP_INPUT_SCANCODE_F6) == id(KeyType::F10));
    CHECK(tap(BSP_INPUT_SCANCODE_F1).empty() && keys.takeFrameRateKey() && !keys.takeFrameRateKey());
    keys.scancode(BSP_INPUT_SCANCODE_LEFTALT, 0);
    CHECK(tap(0x10) == "a'q'");
    CHECK(tap(0x02).empty()); // Alt+1 is nothing
    CHECK(keys.modifiers().alt);
    keys.scancode(BSP_INPUT_SCANCODE_LEFTALT | up, 0);
    CHECK(!keys.modifiers().alt);
    keys.scancode(BSP_INPUT_SCANCODE_FN, 0);
    CHECK(tap(BSP_INPUT_SCANCODE_F1) == id(KeyType::F7));
    CHECK(tap(BSP_INPUT_SCANCODE_F6) == id(KeyType::F12));
    CHECK(tap(BSP_INPUT_SCANCODE_BACKSPACE) == id(KeyType::Delete));
    // Fn goes up before the button: the same button must go up
    keys.leftSpace(true, 0);
    keys.scancode(BSP_INPUT_SCANCODE_FN | up, 0);
    keys.leftSpace(false, 0);
    CHECK(e.take() == "M+ M-");
    keys.leftSpace(true, 0);
    keys.rightSpace(true, 0);
    keys.leftSpace(false, 0);
    keys.rightSpace(false, 0);
    CHECK(e.take() == "L+ R+ L- R-");
    // The USB mouse and the key hold the same button: one down, one up
    keys.leftSpace(true, 0);
    keys.usbMouse(0, 0, 0, 1, 1, 0);
    keys.leftSpace(false, 0);
    CHECK(e.take() == "L+");
    keys.usbMouse(0, 0, 0, 0, 1, 0);
    CHECK(e.take() == "L-");
    keys.usbMouse(0, 0, 0, 0, 2, 0); // a click between two reports
    CHECK(e.take() == "R+ R-");
    keys.usbMouse(5, -3, 2, 0, 0, 0);
    CHECK(e.take() == "W+ W+" && mouse.pos == Position(405, 237));
    keys.usbMouse(-2000, 2000, -1, 0, 0, 0);
    CHECK(e.take() == "W-" && mouse.pos == Position(0, 479));
    keys.leftSpace(true, 0);
    keys.releaseAll();
    keys.leftSpace(false, 0);
    CHECK(e.take() == "L+ L-");
}

void testPointer()
{
    Engine e;
    MouseCoords mouse(400, 240);
    S2Keys keys(e, mouse, 800, 480);
    const uint32_t right = BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, down = BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN;
    int64_t t = 1000000;
    keys.scancode(right, t);
    keys.scancode(right | up, t + 1000);
    CHECK(mouse.pos == Position(401, 240));
    // The way in half a second does not depend on the frame rate, and one
    // late call with the time of the release gives the same.
    int ways[3];
    for(int run = 0; run < 3; ++run)
    {
        keys.pointerTo(Position(400, 240));
        t += 10000000;
        keys.scancode(right, t);
        const int64_t step = run == 0 ? 10000 : (run == 1 ? 70000 : 10000000);
        for(int64_t at = t + step; at < t + 500000; at += step)
            keys.update(at);
        keys.scancode(right | up, t + 500000);
        keys.update(t + 900000);
        ways[run] = mouse.pos.x - 400;
    }
    CHECK(ways[0] > 100 && ways[0] < 120);
    CHECK(abs(ways[0] - ways[1]) <= 4 && abs(ways[0] - ways[2]) <= 4);
    // Both ways at once: diagonal, and it stops at the edge
    keys.pointerTo(Position(700, 400));
    t += 10000000;
    keys.scancode(right, t);
    keys.scancode(down, t);
    keys.update(t + 100000);
    CHECK(mouse.pos.x > 705 && mouse.pos.x - 700 == mouse.pos.y - 400);
    keys.update(t + 3000000);
    CHECK(mouse.pos == Position(799, 479));
    keys.releaseAll();
    keys.update(t + 4000000);

    // Fn + arrow is a key that repeats, one at most for each picture
    keys.scancode(BSP_INPUT_SCANCODE_FN, t);
    keys.scancode(right, t);
    keys.scancode(BSP_INPUT_SCANCODE_FN | up, t);
    CHECK(e.take() == id(KeyType::Right));
    keys.update(t + 399000);
    CHECK(e.take().empty());
    keys.update(t + 401000);
    keys.update(t + 402000);
    CHECK(e.take() == id(KeyType::Right));
    keys.update(t + 5000000);
    CHECK(e.take() == id(KeyType::Right));
    keys.scancode(right | up, t + 5001000);
    keys.update(t + 9000000);
    CHECK(e.take().empty() && mouse.pos == Position(799, 479));
}

std::vector<std::string> shots;
void keepName(const char* name)
{
    shots.push_back(name);
}
std::string noted;
void keepWords(const char* words)
{
    noted += words;
}

void testScript()
{
    Engine e;
    MouseCoords mouse(400, 240);
    S2Keys keys(e, mouse, 800, 480);
    S2Script s;
    CHECK(s.parse("# a comment\r\nwait 100ms\r\nmove 10 20\n click 30 40\nrclick\n\ndblclick\ndown 1 2\nup 30 40\n"
                  "log a b\nkey alt+q\nkey F10\nkey +\nkey ctrl++\ntext Hi u\nshot a/b.ppm\nshot\nwait 1s\nwait 30\nquit\nmove 1 1"));
    int64_t t = 0;
    int calls = 0;
    std::string log;
    while(s.step(t, keys, keepName, keepWords))
    {
        t += 10000;
        ++calls;
        if(calls == 10)
            CHECK(mouse.pos == Position(400, 240));
        CHECK(e.log == "' '" || e.log.find(' ') == std::string::npos); // one thing for each picture
        const std::string now = e.take();
        if(!now.empty())
            log += now + " ";
    }
    CHECK(log == "L+ L- R+ R- L+ L- L+ L- L+ L- a'q' " + id(KeyType::F10) + " '+' c'+' 'H' 'i' ' ' 'u' ");
    CHECK(mouse.pos == Position(30, 40));
    CHECK(shots.size() == 2 && shots[0] == "a_b" && shots[1].empty());
    CHECK(t > 1400000 && t < 1800000);
    CHECK(!s.step(t, keys, keepName, keepWords));
    CHECK(noted == " a b");
    for(const char* bad : {"move 1", "move", "click 5", "click a b", "wait", "wait 5x", "wait -5", "key", "key f99", "key hyper+q",
                           "jump", "text", "text ", "move 1 2 3", "shot a b"})
    {
        S2Script b;
        CHECK(!b.parse(bad) && b.error() == bad);
    }
}

// The fake panel: a task that takes 20 ms for each picture, and looks
// whether the picture changed in that time.
std::mutex lock;
std::condition_variable wake;
const uint16_t *pending, *reading;
bool ending;
int presented, torn;
tpk_display_overlay_fn overlay;
uint16_t lastFirstPixel;
void panel()
{
    std::unique_lock<std::mutex> l(lock);
    for(;;)
    {
        wake.wait(l, [] { return pending || ending; });
        if(!pending)
            return;
        reading = pending;
        pending = nullptr;
        l.unlock();
        std::vector<uint16_t> copy(reading, reading + 800 * 480);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if(memcmp(copy.data(), reading, copy.size() * 2) != 0)
            ++torn;
        lastFirstPixel = copy[0];
        overlay(reading, nullptr, 480, 800, 270, nullptr);
        l.lock();
        ++presented;
        reading = nullptr;
    }
}

int steps, pumps;
void testVideo()
{
    Engine e;
    IVideoDriver* d = CreateVideoInstance(&e);
    CHECK(d->initialize());
    CHECK(d->listVideoModes().size() == 1);
    CHECK(d->createScreen("x", VideoMode(1024, 768), DisplayMode()));
    CHECK(d->getWindowSize() == VideoMode(800, 480));
    const auto* pic = static_cast<const s2_picture*>(d->getMapPointer());
    CHECK(pic && pic->px && pic->stride == 800);
    std::thread thread(panel);
    uint16_t* seen[2] = {pic->px, nullptr};
    for(int i = 0; i < 30; ++i)
    {
        const auto now = reinterpret_cast<const s2_picture*>(d->getMapPointer());
        CHECK(now == pic);
        const int from = i % 2;
        if(i == 1)
            seen[1] = pic->px;
        CHECK(pic->px == seen[from] && seen[0] != seen[1]);
        for(int p = 0; p < 800 * 480; ++p)
            pic->px[p] = static_cast<uint16_t>(i + 1);
        CHECK(d->swapBuffers()); // without clearScreen(): waits by itself
        CHECK(d->messageLoop());
    }
    CHECK(s2_video_save("shot.bmp"));
    s2_video_stop();
    CHECK(presented == 30 && torn == 0 && lastFirstPixel == 30);
    S2FrameStats f;
    s2_video_take_stats(&f);
    CHECK(f.made == 30 && f.waitUs > 5000 && f.presentUs > 15000);
    s2_video_take_stats(&f);
    CHECK(f.made == 0);
    d->setMousePos(Position(900, -5));
    CHECK(d->getMousePos() == Position(799, 0));
    CHECK(*s2_video_error() == '\0');
    d->showErrorMessage("Title", "Text");
    CHECK(std::string(s2_video_error()) == "Title\n\nText");
    s2_video_free();
    CHECK(!s2_video_save("none.bmp"));
    CHECK(!d->swapBuffers());
    {
        const std::lock_guard<std::mutex> l(lock);
        ending = true;
    }
    wake.notify_one();
    thread.join();
    FreeVideoInstance(d);
    CHECK(steps == 30 && pumps == 30);
}

std::vector<uint16_t> panelPicture(480 * 800);
void savePanel(const char* path)
{
    // Turned back, as the player sees it
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6\n800 480\n255\n");
    for(int y = 0; y < 480; ++y)
    {
        for(int x = 0; x < 800; ++x)
        {
            const uint16_t c = panelPicture[x * 480 + 479 - y];
            const uint8_t rgb[3] = {uint8_t((c >> 11) << 3), uint8_t(((c >> 5) & 63) << 2), uint8_t((c & 31) << 3)};
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

void testScreens()
{
    s2_screen_show("Game data not found.\n\n"
                   "Copy the folders DATA and GFX of an installed The Settlers II Gold (the GOG release works) to the folder\n" S2_FOLDER
                   "/S2\non the SD card.",
                   "Press any key to return to the launcher");
    savePanel("screen1.ppm");
    s2_screen_progress("Unpacking the game's files. This is done once and takes some minutes.", "rttr-data.tgz", 37);
    savePanel("screen2.ppm");
    s2_screen_progress("x", nullptr, 1000);
    // Longer than the screen, words longer than a line, bytes outside of ASCII
    std::string text(5000, 'W');
    for(size_t i = 0; i < text.size(); i += 7)
        text[i] = static_cast<char>(i * 31);
    for(char& c : text)
        c = c == '\0' ? 'x' : c;
    s2_screen_show(text.c_str(), text.c_str());
    s2_screen_end();
    s2_screen_end();
}
} // namespace

// What the files under test ask of the rest of the badge

extern "C" {
int64_t esp_timer_get_time(void)
{
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count() + 1;
}
void vTaskDelay(TickType_t ticks)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ticks));
}
void __real__ZN18VideoDriverWrapper11clearScreenEv(void*) {}
void __real__ZN18VideoDriverWrapper11swapBuffersEv(void*) {}
uint16_t* tpk_display_alloc_buffer(size_t w, size_t h)
{
    return static_cast<uint16_t*>(calloc(w * h, 2));
}
esp_err_t tpk_display_init(size_t, size_t)
{
    return ESP_OK;
}
void tpk_display_set_overlay(tpk_display_overlay_fn fn, void*)
{
    overlay = fn;
}
void tpk_display_present_async(const uint16_t* picture)
{
    {
        const std::lock_guard<std::mutex> l(lock);
        pending = picture;
    }
    wake.notify_one();
}
bool tpk_display_picture_busy(const uint16_t* picture)
{
    const std::lock_guard<std::mutex> l(lock);
    return picture == pending || picture == reading;
}
bool tpk_display_present_wait_ms(uint32_t ms)
{
    for(uint32_t i = 0; i < ms; ++i)
    {
        {
            const std::lock_guard<std::mutex> l(lock);
            if(!pending && !reading)
                return true;
        }
        vTaskDelay(1);
    }
    return false;
}
esp_err_t bsp_display_get_parameters(size_t* w, size_t* h, bsp_display_color_format_t* format, bsp_display_endianness_t*)
{
    *w = 480;
    *h = 800;
    *format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB;
    return ESP_OK;
}
bsp_display_rotation_t bsp_display_get_default_rotation()
{
    return BSP_DISPLAY_ROTATION_270;
}
esp_err_t bsp_display_blit(size_t, size_t, size_t w, size_t h, const void* buffer)
{
    memcpy(panelPicture.data(), buffer, w * h * 2);
    return ESP_OK;
}
esp_err_t bsp_display_wait(uint32_t)
{
    return ESP_OK;
}
}
bool s2_input_pump(S2Keys&)
{
    ++pumps;
    return true;
}
bool s2_autotest_step(S2Keys&)
{
    ++steps;
    return true;
}
void s2_probe_memory() {}
void AudioTanmatsu::poll() {}

int main()
{
    testKeys();
    testPointer();
    testScript();
    testVideo();
    testScreens();
    printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
    return failures != 0;
}
