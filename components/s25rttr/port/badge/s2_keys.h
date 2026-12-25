// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's keys and a USB mouse as the engine's events. No ESP-IDF calls
// in here, so that test/ can run it on the PC. All times are microseconds;
// every call has the time of the event, not of the call: a game step of a
// second must not make the pointer stand still or run on.
//
// The game is played with a mouse. Without one the keys make a pointer
// (docs/scout/ui.md, "Proposed key map"):
//   arrows          move the pointer, faster while held
//   left space      left mouse button      right space   right mouse button
//   middle space    the space key          Fn + left space   middle button
//   Fn + arrows     the arrow keys: scroll the map, lists, the text cursor
//   Fn + F1..F6     F7..F12                Fn + Backspace    Delete
//   F1  the frame rate on screen    F5  F12, the game menu    F6  F10, settings
#pragma once

#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include <array>
#include <cstddef>
#include <cstdint>

class VideoDriverLoaderInterface;

class S2Keys
{
public:
    enum Button
    {
        Left,
        Right,
        Middle
    };

    // mouse is the video driver's own mouse state: the engine reads it too.
    S2Keys(VideoDriverLoaderInterface& engine, MouseCoords& mouse, int width, int height)
        : engine_(engine), mouse_(mouse), width_(width), height_(height)
    {}

    // A code of the BSP: PC set 1, a release has bit 7 set.
    void scancode(uint32_t code, int64_t t);
    // The three parts of the space bar send navigation events, and one
    // scancode for all of them, which says nothing here.
    void leftSpace(bool pressed, int64_t t);
    void rightSpace(bool pressed, int64_t t);
    void middleSpace(bool pressed, int64_t t);
    void usbMouse(int dx, int dy, int wheel, uint8_t buttons, uint8_t changed, int64_t t);
    // Moves the pointer up to this time and repeats a held key. After the
    // events, once a picture.
    void update(int64_t t);

    void pointerTo(Position pos);
    void button(Button which, bool pressed);
    void send(KeyEvent ke);
    // The engine put the pointer somewhere.
    void warped() { restX_ = restY_ = 0; }
    KeyEvent modifiers() const;

    // Events were lost: nothing may stay down.
    void releaseAll();

    // F1 was pressed since the last call.
    bool takeFrameRateKey();

private:
    void moveKeys(int64_t t);
    void pointerBy(int dx, int dy);
    void arrow(unsigned which, bool pressed, int64_t t);
    void apply(Button which);

    VideoDriverLoaderInterface& engine_;
    MouseCoords& mouse_;
    int width_, height_;

    bool fn_ = false;
    std::array<bool, 2> shift_{}, ctrl_{}, alt_{};
    bool frameRateKey_ = false;

    // The pointer keys: which arrow is down (left, right, up, down), since
    // when, and up to which time the movement was done.
    std::array<bool, 4> arrowDown_{}, arrowIsKey_{};
    int64_t arrowSince_ = 0, movedUntil_ = 0;
    int32_t restX_ = 0, restY_ = 0; // parts of a pixel, 1/1000000

    // Which source holds a mouse button: the keys and the USB mouse share
    // one state.
    std::array<bool, 3> keyButton_{}, usbButton_{};
    bool leftSpaceIsMiddle_ = false;

    KeyEvent repeatEvent_;
    uint32_t repeatCode_ = 0; // 0: no key repeats
    int64_t repeatAt_ = 0;
};
