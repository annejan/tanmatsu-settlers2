// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game as one call. The caller owns the process or the task: host main on
// the PC, the game task on the badge (128 KB of stack to start with).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Runs the game from the start to "quit". One call per program start: the
// engine keeps singletons. Returns 0 after a normal end, 1 when the folders,
// the log or the first settings could not be made, 2 when the engine did not
// start (no video driver, game data missing), 3 when an exception ended it.
// Nothing is thrown to the caller.
int s2_engine_main(void);

// The reason of the last return code other than 0, for a message on the
// screen. Never NULL; the text is also in the log.
const char* s2_engine_error(void);

#ifdef __cplusplus
}
#endif
