// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The PC window of the Tanmatsu port, made from upstream's VideoSDL2.cpp: shows the 800x480 picture that the software
// renderer painted. SDL_VIDEODRIVER=dummy runs it without a screen.
//
// S2_SCRIPT=<file> plays a test. One action a line, and each line takes one frame; # starts a comment:
//   wait N            N frames without an action
//   move X Y          move the pointer. The game looks for the map point below it while it draws the next frame: before
//                     a click on the map, move there and wait 2
//   click X Y         left button down, one frame later up
//   dblclick X Y      the same as a double click
//   rclick X Y        right button down, one frame later up
//   down X Y, up X Y  left button only down or only up, for dragging
//   key NAME          Return Space Left Up Right Down Backspace Delete Shift Tab End Home Escape Print F1..F12, or a
//                     character; ctrl+, alt+ and shift+ may stand before it: key ctrl+s
//   text WORDS        the rest of the line as typed characters
//   shot FILE.ppm     write the frame that was shown last
//   log WORDS         write the rest of the line and the time to the standard output
//   quit              close the window
// After the last line the game goes on without a script.

#include "driver/VideoDriver.h"
#include "driver/VideoDriverLoaderInterface.h"
#include "s2_picture.h"
#include "s25util/utf8.h"
#include <SDL.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {
constexpr int WIDTH = 800, HEIGHT = 480;
/// Wider than the picture: finds code that takes the width for the stride
constexpr int STRIDE = WIDTH + 32;

void setSpecialKeys(KeyEvent& ke, const SDL_Keymod mod)
{
    ke.ctrl = (mod & KMOD_CTRL);
    ke.shift = (mod & KMOD_SHIFT);
    ke.alt = (mod & KMOD_ALT);
}

class VideoHost final : public VideoDriver
{
public:
    explicit VideoHost(VideoDriverLoaderInterface* callBack) : VideoDriver(callBack) {}
    ~VideoHost() override { destroyScreen(); }

    const char* getName() const override { return "(SDL2) 800x480 picture"; }
    bool initialize() override;
    bool createScreen(const std::string& title, VideoMode newSize, DisplayMode displayMode) override;
    bool resizeScreen(VideoMode, DisplayMode) override { return true; }
    void destroyScreen() override;
    bool swapBuffers() override;
    bool messageLoop() override;
    unsigned long getTickCount() const override { return SDL_GetTicks(); }
    OpenGL_Loader_Proc getLoaderFunction() const override { return nullptr; }
    std::vector<VideoMode> listVideoModes() const override { return {VideoMode(WIDTH, HEIGHT)}; }
    void setMousePos(Position pos) override;
    KeyEvent getModKeyState() const override;
    void* getMapPointer() const override { return const_cast<s2_picture*>(&picture_); }
    bool isOpenGL() const override { return false; }
    void showErrorMessage(const std::string& title, const std::string& message) override;

private:
    void keyDown(const SDL_KeyboardEvent& ev);
    bool runScript();
    bool runLine(const std::string& line);
    void scriptKey(std::string name);
    void saveShown(const std::string& path) const;

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    /// Two pictures in turn, as on the badge: a frame that is not painted completely shows
    std::vector<uint16_t> pixels_[2];
    unsigned next_ = 0;
    s2_picture picture_ = {nullptr, 0};

    std::vector<std::string> script_;
    size_t scriptLine_ = 0;
    unsigned waitFrames_ = 0;
    /// Button that a click has to release in the next frame
    int release_ = 0;
};

bool VideoHost::initialize()
{
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    initialized = SDL_InitSubSystem(SDL_INIT_VIDEO) == 0;
    if(!initialized)
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
    return initialized;
}

bool VideoHost::createScreen(const std::string& title, VideoMode, DisplayMode)
{
    if(!initialized)
        return false;
    window_ = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, WIDTH, HEIGHT, 0);
    if(window_)
        renderer_ = SDL_CreateRenderer(window_, -1, 0);
    if(renderer_)
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
    if(!texture_)
    {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return false;
    }
    for(auto& pixels : pixels_)
        pixels.assign(size_t(STRIDE) * HEIGHT, 0);
    next_ = 0;
    picture_ = {pixels_[0].data(), STRIDE};
    displayMode_ = DisplayMode::Windowed;
    setNewSize(VideoMode(WIDTH, HEIGHT), Extent(WIDTH, HEIGHT));
    SDL_ShowCursor(0);

    if(const char* path = std::getenv("S2_SCRIPT"))
    {
        std::ifstream file(path);
        if(!file)
            std::fprintf(stderr, "S2_SCRIPT: cannot read %s\n", path);
        script_.clear();
        scriptLine_ = 0;
        for(std::string line; std::getline(file, line);)
        {
            if(!line.empty() && line.back() == '\r')
                line.pop_back();
            if(line.find_first_not_of(" \t") != std::string::npos && line.front() != '#')
                script_.push_back(line);
        }
    }
    return true;
}

void VideoHost::destroyScreen()
{
    if(!initialized)
        return;
    SDL_DestroyTexture(texture_);
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
    texture_ = nullptr;
    renderer_ = nullptr;
    window_ = nullptr;
    picture_ = {nullptr, 0};
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    initialized = false;
}

bool VideoHost::swapBuffers()
{
    if(!texture_)
        return false;
    SDL_UpdateTexture(texture_, nullptr, pixels_[next_].data(), STRIDE * 2);
    SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    SDL_RenderPresent(renderer_);
    next_ ^= 1;
    picture_.px = pixels_[next_].data();
    return true;
}

void VideoHost::keyDown(const SDL_KeyboardEvent& ev)
{
    KeyEvent ke;
    const SDL_Keycode sym = ev.keysym.sym;
    switch(sym)
    {
        case SDLK_RETURN: ke.kt = KeyType::Return; break;
        case SDLK_SPACE: ke.kt = KeyType::Space; break;
        case SDLK_LEFT: ke.kt = KeyType::Left; break;
        case SDLK_RIGHT: ke.kt = KeyType::Right; break;
        case SDLK_UP: ke.kt = KeyType::Up; break;
        case SDLK_DOWN: ke.kt = KeyType::Down; break;
        case SDLK_BACKSPACE: ke.kt = KeyType::Backspace; break;
        case SDLK_DELETE: ke.kt = KeyType::Delete; break;
        case SDLK_LSHIFT:
        case SDLK_RSHIFT: ke.kt = KeyType::Shift; break;
        case SDLK_TAB: ke.kt = KeyType::Tab; break;
        case SDLK_HOME: ke.kt = KeyType::Home; break;
        case SDLK_END: ke.kt = KeyType::End; break;
        case SDLK_ESCAPE: ke.kt = KeyType::Escape; break;
        case SDLK_PRINTSCREEN: ke.kt = KeyType::Print; break;
        default:
            if(sym >= SDLK_F1 && sym <= SDLK_F12)
                ke.kt = static_cast<KeyType>(static_cast<int>(KeyType::F1) + sym - SDLK_F1);
    }
    setSpecialKeys(ke, SDL_Keymod(ev.keysym.mod));
    if(ke.kt != KeyType::Invalid)
        CallBack->msgKeyDown(ke);
    else if((ke.alt || ke.ctrl) && sym >= 'a' && sym <= 'z')
    {
        ke.kt = KeyType::Char;
        ke.c = static_cast<char32_t>(sym);
        CallBack->msgKeyDown(ke);
    }
}

bool VideoHost::messageLoop()
{
    SDL_Event ev;
    while(SDL_PollEvent(&ev))
    {
        switch(ev.type)
        {
            case SDL_QUIT: return false;
            case SDL_KEYDOWN: keyDown(ev.key); break;
            case SDL_TEXTINPUT:
            {
                KeyEvent ke(U'\0');
                setSpecialKeys(ke, SDL_GetModState());
                for(const char32_t c : s25util::utf8to32(ev.text.text))
                {
                    ke.c = c;
                    CallBack->msgKeyDown(ke);
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
            {
                const bool down = ev.type == SDL_MOUSEBUTTONDOWN;
                mouse_xy.pos = Position(ev.button.x, ev.button.y);
                if(ev.button.button == SDL_BUTTON_LEFT)
                {
                    mouse_xy.ldown = down;
                    down ? CallBack->msgLeftDown(mouse_xy) : CallBack->msgLeftUp(mouse_xy);
                } else if(ev.button.button == SDL_BUTTON_RIGHT)
                {
                    mouse_xy.rdown = down;
                    down ? CallBack->msgRightDown(mouse_xy) : CallBack->msgRightUp(mouse_xy);
                } else if(ev.button.button == SDL_BUTTON_MIDDLE)
                {
                    mouse_xy.mdown = down;
                    down ? CallBack->msgMiddleDown(mouse_xy) : CallBack->msgMiddleUp(mouse_xy);
                }
                break;
            }
            case SDL_MOUSEWHEEL:
                if(ev.wheel.y > 0)
                    CallBack->msgWheelUp(mouse_xy);
                else if(ev.wheel.y < 0)
                    CallBack->msgWheelDown(mouse_xy);
                break;
            case SDL_MOUSEMOTION:
                // Moving the pointer from here also sends an event
                if(mouse_xy.pos != Position(ev.motion.x, ev.motion.y))
                {
                    mouse_xy.pos = Position(ev.motion.x, ev.motion.y);
                    CallBack->msgMouseMove(mouse_xy);
                }
                break;
            default: break;
        }
    }
    return runScript();
}

void VideoHost::setMousePos(Position pos)
{
    mouse_xy.pos = pos;
    SDL_WarpMouseInWindow(window_, pos.x, pos.y);
}

KeyEvent VideoHost::getModKeyState() const
{
    KeyEvent ke;
    setSpecialKeys(ke, SDL_GetModState());
    return ke;
}

void VideoHost::showErrorMessage(const std::string& title, const std::string& message)
{
    std::fprintf(stderr, "%s: %s\n", title.c_str(), message.c_str());
    if(script_.empty())
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), nullptr);
}

bool VideoHost::runScript()
{
    if(release_)
    {
        const bool left = release_ == SDL_BUTTON_LEFT;
        (left ? mouse_xy.ldown : mouse_xy.rdown) = false;
        release_ = 0;
        left ? CallBack->msgLeftUp(mouse_xy) : CallBack->msgRightUp(mouse_xy);
        mouse_xy.dbl_click = false; // ctrlTable looks at it when the button goes up
        return true;
    }
    if(waitFrames_)
    {
        --waitFrames_;
        return true;
    }
    if(scriptLine_ >= script_.size())
        return true;
    return runLine(script_[scriptLine_++]);
}

bool VideoHost::runLine(const std::string& line)
{
    std::istringstream in(line);
    std::string action;
    in >> action >> std::ws;
    const std::string rest(std::istreambuf_iterator<char>(in), {});
    std::istringstream args(rest);

    if(action == "quit")
        return false;
    if(action == "wait")
    {
        args >> waitFrames_;
        waitFrames_ = waitFrames_ ? waitFrames_ - 1 : 0;
    } else if(action == "key")
        scriptKey(rest);
    else if(action == "text")
    {
        for(const char32_t c : s25util::utf8to32(rest))
            CallBack->msgKeyDown(KeyEvent(c));
    } else if(action == "shot")
        saveShown(rest);
    else if(action == "log")
    {
        std::printf("script: %s at %u ms\n", rest.c_str(), static_cast<unsigned>(SDL_GetTicks()));
        std::fflush(stdout);
    } else
    {
        const bool right = action == "rclick", click = right || action == "click" || action == "dblclick";
        int x, y;
        if(!(args >> x >> y) || (!click && action != "move" && action != "down" && action != "up"))
        {
            std::fprintf(stderr, "S2_SCRIPT: not understood: %s\n", line.c_str());
            return true;
        }
        if(mouse_xy.pos != Position(x, y))
        {
            mouse_xy.pos = Position(x, y);
            CallBack->msgMouseMove(mouse_xy);
        }
        if(right)
        {
            mouse_xy.rdown = true;
            release_ = SDL_BUTTON_RIGHT;
            CallBack->msgRightDown(mouse_xy);
        } else if(click || action == "down")
        {
            mouse_xy.ldown = true;
            mouse_xy.dbl_click = action == "dblclick";
            release_ = click ? SDL_BUTTON_LEFT : 0;
            CallBack->msgLeftDown(mouse_xy);
        } else if(action == "up")
        {
            mouse_xy.ldown = false;
            CallBack->msgLeftUp(mouse_xy);
        }
    }
    return true;
}

void VideoHost::scriptKey(std::string name)
{
    static constexpr const char* names[] = {"",          "Space",  "Return", "Left", "Up",     "Right", "Down",
                                            "Backspace", "Delete", "Shift",  "Tab",  "F1",     "F2",    "F3",
                                            "F4",        "F5",     "F6",     "F7",   "F8",     "F9",    "F10",
                                            "F11",       "F12",    "End",    "Home", "Escape", "Print"};
    KeyEvent ke;
    const auto take = [&name](const std::string& prefix) {
        const bool found = name.size() > prefix.size() && name.compare(0, prefix.size(), prefix) == 0;
        if(found)
            name.erase(0, prefix.size());
        return found;
    };
    for(bool more = true; more;)
    {
        more = false;
        if(take("ctrl+"))
            more = ke.ctrl = true;
        else if(take("alt+"))
            more = ke.alt = true;
        else if(take("shift+"))
            more = ke.shift = true;
    }
    const auto* const it = std::find(std::begin(names) + 1, std::end(names), name);
    if(it != std::end(names))
        ke.kt = static_cast<KeyType>(it - std::begin(names));
    else
    {
        const std::u32string text = s25util::utf8to32(name);
        if(text.size() != 1)
        {
            std::fprintf(stderr, "S2_SCRIPT: no such key: %s\n", name.c_str());
            return;
        }
        ke.kt = KeyType::Char;
        ke.c = text[0];
    }
    CallBack->msgKeyDown(ke);
    if(ke.kt == KeyType::Space) // SDL sends a character after it
        CallBack->msgKeyDown(KeyEvent(U' '));
}

void VideoHost::saveShown(const std::string& path) const
{
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if(!file)
    {
        std::fprintf(stderr, "S2_SCRIPT: cannot write %s\n", path.c_str());
        return;
    }
    const std::vector<uint16_t>& shown = pixels_[next_ ^ 1];
    std::fprintf(file, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
    std::vector<uint8_t> row(WIDTH * 3);
    for(int y = 0; y < HEIGHT; ++y)
    {
        for(int x = 0; x < WIDTH; ++x)
        {
            const unsigned c = shown[size_t(y) * STRIDE + x], r = c >> 11, g = c >> 5 & 63, b = c & 31;
            row[x * 3] = static_cast<uint8_t>(r << 3 | r >> 2);
            row[x * 3 + 1] = static_cast<uint8_t>(g << 2 | g >> 4);
            row[x * 3 + 2] = static_cast<uint8_t>(b << 3 | b >> 2);
        }
        std::fwrite(row.data(), 1, row.size(), file);
    }
    std::fclose(file);
}
} // namespace

IVideoDriver* CreateVideoInstance(VideoDriverLoaderInterface* CallBack)
{
    return new VideoHost(CallBack);
}

void FreeVideoInstance(IVideoDriver* driver)
{
    delete driver;
}
