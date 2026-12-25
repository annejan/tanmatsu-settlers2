# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""The main loop. Client and server are one thread and talk through a pipe
(port/platform/pipe_socket.cpp). Each game step needs an answer from both, and
upstream turns them once a picture: at 20 pictures a second the game ran at
half speed (docs/scout/platform.md, section 4). Turn them more often, but not
longer than 40 ms, so that slow steps do not stop the picture."""
EDITS = [
    ("libs/s25main/GameManager.cpp",
     "    GAMECLIENT.run();\n    GAMESERVER.run();\n",
     "    const auto s2LoopEnd = std::chrono::steady_clock::now() + std::chrono::milliseconds(40);\n"
     "    for(int s2Turn = 0; s2Turn < 6; ++s2Turn)\n    {\n"
     "        GAMECLIENT.run();\n        GAMESERVER.run();\n"
     "        if(std::chrono::steady_clock::now() >= s2LoopEnd)\n            break;\n    }\n"),
    ("libs/s25main/GameManager.cpp", '#include "GameManager.h"\n', '#include "GameManager.h"\n#include <chrono>\n'),
]
