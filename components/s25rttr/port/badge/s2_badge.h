// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the files of port/badge share with each other.
#pragma once

#include <cstdint>

class S2Keys;

// s2_tanmatsu.cpp

// Asks for the launcher from a task that must go on or that has a small
// stack: a task of its own does the rest.
void s2_leave_now();
#ifndef S2_RELEASE
// Game task, once a picture: finds the largest free block of PSRAM when the
// heartbeat wants to know.
void s2_probe_memory();
#endif

// s2_input.cpp

// Starts the task that empties the BSP's input queue (32 places) and reads
// the USB mouse.
void s2_input_start();
// The task stops: the error screen reads the BSP's queue itself.
void s2_input_stop();
// Game task, once a picture: gives what came in to the engine. False when
// the player wants to leave.
bool s2_input_pump(S2Keys& keys);

// s2_video.cpp

struct S2FrameStats
{
    uint32_t made;                    // pictures that the engine finished
    uint32_t gameUs, drawUs, waitUs;  // for a picture: steps of the game, drawing, waiting for a free picture
    uint32_t longestGameUs;
    uint32_t presentUs;  // from the offer until the picture is turned into the panel's memory
};
// Averages since the last call.
void s2_video_take_stats(S2FrameStats* out);
void s2_video_toggle_fps();
// Game task: the last finished picture as a BMP file.
bool s2_video_save(const char* path);
// Another task than the game's: the game stops for good at the end of its
// picture. Waits for that, for a second at most.
void s2_video_park_game();
// Waits, for half a second at most, until the last picture is on the panel.
void s2_video_stop();
// Game task, after s2_video_stop() and the last picture: makes room for the
// error screen.
void s2_video_free();
// The text of an error message that the engine showed less than 10 seconds
// ago, or an empty one.
const char* s2_video_error();

// s2_autotest.cpp, debug builds only

#ifndef S2_RELEASE
// Game task, once a picture. False when the script is over.
bool s2_autotest_step(S2Keys& keys);
// The files are ready and the engine starts: the script's limit counts from here.
void s2_autotest_begin();
// The files are still being unpacked: the guard waits longer.
void s2_autotest_alive();
// Somebody pressed a key: a game without a script may stay.
void s2_autotest_person();
#endif
