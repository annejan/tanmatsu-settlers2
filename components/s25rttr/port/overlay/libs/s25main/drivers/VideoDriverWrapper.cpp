// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: one screen of 800x480 that never changes its size, no OpenGL and no textures. The
// driver gives the picture to draw into, see s2_picture.h.

#include "VideoDriverWrapper.h"
#include "FrameCounter.h"
#include "RTTR_Version.h"
#include "WindowManager.h"
#include "network/GameClient.h"
#include "driver/VideoInterface.h"
#include "helpers/roundToNextPow2.h"
#include "mygettext/mygettext.h"
#include "ogl/OpenGLRenderer.h"
#include "rd2d.h"
#include "s2_picture.h"
#include "s25util/Log.h"
#include "s25util/error.h"
#include <ctime>

VideoDriverWrapper::VideoDriverWrapper()
    : videodriver(nullptr, nullptr), renderer_(nullptr), enableMouseWarping(true), texture_current(0)
{}

VideoDriverWrapper::~VideoDriverWrapper()
{
    unloadDriver();
}

bool VideoDriverWrapper::initialize()
{
    if(!videodriver || !videodriver->initialize())
    {
        unloadDriver();
        return false;
    }

    LOG.write(_("Loaded video driver \"%1%\"\n")) % getName();

    frameCtr_ = std::make_unique<FrameCounter>();
    frameLimiter_ = std::make_unique<FrameLimiter>();

    return true;
}

bool VideoDriverWrapper::loadDriver(IVideoDriver* existingDriver)
{
    unloadDriver();
    videodriver = Handle(existingDriver, [](IVideoDriver* p) { delete p; });
    return initialize();
}

bool VideoDriverWrapper::loadDriver(std::string& preference)
{
    unloadDriver();
    if(!driver_wrapper.load(drivers::DriverType::Video, preference))
        return false;

    auto createVideoInstance = driver_wrapper.getFunction<CreateVideoInstance_t>("CreateVideoInstance");
    auto freeVideoInstance = driver_wrapper.getFunction<FreeVideoInstance_t>("FreeVideoInstance");
    RTTR_Assert(createVideoInstance && freeVideoInstance);

    videodriver = Handle(createVideoInstance(&WINDOWMANAGER), freeVideoInstance);
    return initialize();
}

void VideoDriverWrapper::unloadDriver()
{
    rd_set_picture(nullptr, 0, 0, 0);
    videodriver.reset();
    driver_wrapper.unload();
    renderer_.reset();
}

bool VideoDriverWrapper::createScreen(const VideoMode size, const DisplayMode displayMode)
{
    if(!videodriver)
    {
        s25util::fatal_error("No video driver selected!");
        return false;
    }

    if(!videodriver->createScreen(rttr::version::getTitle(), size, displayMode))
    {
        s25util::fatal_error("Could not create window!");
        return false;
    }

    if(!loadAllExtensions())
        return false;

    renewViewport();
    clearScreen();

    // Show the empty picture
    swapBuffers();

    // WindowManager informieren
    WINDOWMANAGER.msgScreenResize(getRenderSize());

    return true;
}

bool VideoDriverWrapper::resizeScreen(const VideoMode, const DisplayMode)
{
    return videodriver != nullptr;
}

bool VideoDriverWrapper::destroyScreen()
{
    if(!videodriver)
    {
        s25util::fatal_error("No video driver selected!");
        return false;
    }

    rd_set_picture(nullptr, 0, 0, 0);
    videodriver->destroyScreen();

    return true;
}

void VideoDriverWrapper::showErrorMessage(const std::string& title, const std::string& message)
{
    if(videodriver)
        videodriver->showErrorMessage(title, message);
}

void VideoDriverWrapper::setTargetFramerate(int target)
{
    frameLimiter_->setTargetFramerate(target);
    if(!setHwVSync(target == 0) && target == 0) // Fallback if no HW vsync but was requested
        frameLimiter_->setTargetFramerate(60);
}

unsigned VideoDriverWrapper::getFPS() const
{
    return frameCtr_->getFrameRate();
}

void VideoDriverWrapper::cleanUp() {}

unsigned VideoDriverWrapper::generateTexture()
{
    return 1;
}

void VideoDriverWrapper::bindTexture(unsigned) {}

void VideoDriverWrapper::deleteTexture(unsigned) {}

KeyEvent VideoDriverWrapper::getModKeyState() const
{
    if(videodriver)
        return videodriver->getModKeyState();
    return KeyEvent();
}

void VideoDriverWrapper::swapBuffers()
{
    if(!videodriver)
    {
        s25util::fatal_error("No video driver selected!");
        return;
    }
    frameLimiter_->sleepTillNextFrame(FrameCounter::clock::now());
    rd_finish(); // the last lines of the terrain
    videodriver->swapBuffers();
    renewViewport();
    FrameCounter::clock::time_point now = FrameCounter::clock::now();
    frameLimiter_->update(now);
    frameCtr_->update(now);
}

void VideoDriverWrapper::clearScreen()
{
    // The terrain covers the whole screen in a game. GameManager calls this for every picture all the same: the badge's
    // driver waits here until the panel has let go of the picture (port/badge/s2_video.cpp).
    if(rd_screen.px && GAMECLIENT.getState() != ClientState::Game)
        rd_fill(&rd_screen, 0, 0, rd_screen.width, rd_screen.height, 0xFF000000);
}

bool VideoDriverWrapper::run()
{
    if(!videodriver)
    {
        s25util::fatal_error("No video driver selected!");
        return false;
    }

    return videodriver->messageLoop();
}

Extent VideoDriverWrapper::calcPreferredTextureSize(const Extent& minSize) const
{
    return Extent(helpers::roundToNextPowerOfTwo(minSize.x), helpers::roundToNextPowerOfTwo(minSize.y));
}

bool VideoDriverWrapper::setHwVSync(bool)
{
    return false;
}

/// Takes the driver's picture for the next frame
void VideoDriverWrapper::renewViewport()
{
    const auto* picture = static_cast<const s2_picture*>(getMapPointer());
    const Extent size = picture ? getRenderSize() : Extent(0, 0);
    if(picture)
        rd_set_picture(picture->px, picture->stride, size.x, size.y);
    else
        rd_set_picture(nullptr, 0, 0, 0);
}

bool VideoDriverWrapper::loadAllExtensions()
{
    renderer_ = std::make_unique<OpenGLRenderer>();
    return true;
}

unsigned VideoDriverWrapper::getTickCount()
{
    if(!videodriver)
        return (unsigned)time(nullptr);

    return (unsigned)videodriver->getTickCount();
}

std::string VideoDriverWrapper::getName() const
{
    const char* name = (videodriver) ? videodriver->getName() : nullptr;
    return (name) ? name : "";
}

void* VideoDriverWrapper::loadExtension(const std::string&)
{
    return nullptr;
}

Position VideoDriverWrapper::getMousePos() const
{
    if(!videodriver)
        return Position::invalid();
    return videodriver->getMousePos();
}

bool VideoDriverWrapper::isLeftDown()
{
    if(!videodriver)
        return false;

    return videodriver->getMouseStateL();
}

bool VideoDriverWrapper::isRightDown()
{
    if(!videodriver)
        return false;

    return videodriver->getMouseStateR();
}

bool VideoDriverWrapper::isTouch()
{
    if(!videodriver)
        return false;

    return videodriver->isTouchEvent();
}

void VideoDriverWrapper::setMousePos(const Position& newPos)
{
    if(!videodriver || !enableMouseWarping)
        return;

    videodriver->setMousePos(newPos);
}

std::set<VideoMode> VideoDriverWrapper::listVideoModes() const
{
    return {MinWindowSize};
}

std::set<VideoMode> VideoDriverWrapper::getDefaultWindowSizes() const
{
    return {MinWindowSize};
}

bool VideoDriverWrapper::hasVSync() const
{
    return false;
}

void* VideoDriverWrapper::getMapPointer() const
{
    if(!videodriver)
        return nullptr;

    return videodriver->getMapPointer();
}

VideoMode VideoDriverWrapper::getWindowSize() const
{
    return MinWindowSize;
}

Extent VideoDriverWrapper::getRenderSize() const
{
    return Extent(MinWindowSize.width, MinWindowSize.height);
}

DisplayMode VideoDriverWrapper::getDisplayMode() const
{
    return videodriver->getDisplayMode();
}

float VideoDriverWrapper::getDpiScale() const
{
    return 1.f;
}

const GuiScale& VideoDriverWrapper::getGuiScale() const
{
    static constexpr GuiScale scale(100);
    return scale;
}

void VideoDriverWrapper::setGuiScalePercent(unsigned) {}

GuiScaleRange VideoDriverWrapper::getGuiScaleRange() const
{
    return GuiScaleRange{100, 100, 100};
}
