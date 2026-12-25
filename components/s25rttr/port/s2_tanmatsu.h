// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Settlers II on the Tanmatsu: what main/ and port/badge share.
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S2_SD_MOUNT "/sd"
// The game's folder as the player sees it on the card.
#define S2_FOLDER   "/settlers2"
#define S2_GAME_DIR S2_SD_MOUNT S2_FOLDER

// Shows a message and goes back to the launcher. Does not return.
typedef void (*s2_fatal_fn)(const char* message);

// Starts the game on a task of its own and returns at once. The task unpacks
// the *.tgz files in S2_GAME_DIR, looks for the game data, and runs the
// engine. The game's end, exit() and the power button lead to the launcher.
void s2_tanmatsu_start(s2_fatal_fn fatal);

// Back to the launcher from any task: stops sound, picture, input and USB,
// closes the log. Does not return. When a step hangs, a timer restarts the
// badge after 8 s.
void s2_tanmatsu_quit(void);

// The start and error screens (badge/s2_screen.c): text only, and not while
// the game shows pictures. Long lines are broken at 44 characters.
void s2_screen_show(const char* message, const char* footer);
// The same with a bar: name can be NULL, percent is 0 to 100.
void s2_screen_progress(const char* message, const char* name, unsigned percent);
// Gives the screen's memory back. The picture stays on the panel.
void s2_screen_end(void);

#ifndef S2_RELEASE
// Debug builds: reads S2_GAME_DIR/autotest.txt, renames it to autotest.done
// (badge/s2_autotest.cpp has the commands).
void s2_autotest_load(void);
// First thing in app_main(): a timer that goes back to the launcher when
// nobody is at the badge, so that badgelink can reach it again.
void s2_autotest_guard(void);
#endif

#ifdef __cplusplus
}
#endif
