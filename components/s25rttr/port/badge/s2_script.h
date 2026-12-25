// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A test script that plays the game, one command a line: the commands of
// S2_SCRIPT on the PC (host/VideoHost.cpp), and times for a badge whose
// frame rate nobody knows. No ESP-IDF calls in here: test/ runs it on the PC.
//   wait 20         pictures; with a unit it is a time: wait 500ms, wait 3s
//   move X Y        the pointer. The game looks for the map point below it
//                   while it draws the next picture: before a click on the
//                   map, move there and wait 2
//   click [X Y]     rclick [X Y]    dblclick [X Y]    down [X Y]    up [X Y]
//   key NAME        a character, or: Return Escape Tab Backspace Delete Home
//                   End Left Right Up Down Space Shift Print F1..F12, with
//                   alt+ ctrl+ shift+ before it
//   text WORDS      types the rest of the line, ASCII only
//   shot [NAME]     a picture of the screen
//   log WORDS       the rest of the line and the time go to the log
//   quit
// These are the engine's keys, not the badge's. Empty lines and lines that
// start with # do nothing. The end of the script is a quit.
#pragma once

#include "driver/KeyEvent.h"
#include <cstdint>
#include <string>
#include <vector>

class S2Keys;

class S2Script
{
public:
    enum class What : uint8_t
    {
        Wait,
        Move,
        Down,
        Up,
        Key,
        Shot,
        Log,
        Quit
    };
    struct Step
    {
        explicit Step(What w) : what(w) {}

        What what;
        uint8_t button = 0; // Down, Up: 0 left, 1 right
        int x = 0, y = 0;   // Move: the place. Wait: x pictures, y ms
        KeyEvent key;
        std::string text; // Shot, Log
    };

    // Adds the commands of a text. False: error() names the first bad line.
    // The good ones are in the script all the same.
    bool parse(const std::string& text);
    const std::string& error() const { return error_; }
    size_t size() const { return steps_.size(); }

    // Once a picture: does the next step, one at a time, so that the engine
    // sees a button go down in one picture and up in another. False: over.
    bool step(int64_t nowUs, S2Keys& keys, void (*save)(const char* name), void (*note)(const char* words));

private:
    bool command(const std::string& line);

    std::vector<Step> steps_;
    size_t next_ = 0;
    int64_t waitUntil_ = 0;
    int waitPictures_ = 0;
    std::string error_;
};
