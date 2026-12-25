# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the engine leaves to the operating system."""
EDITS = [
    # No replays: two seeks and a flush for each game step on the SD card. The
    # game goes on without one (GameClient::startReplayRecording).
    ("libs/s25main/Replay.cpp",
     "    // Deny overwrite, also avoids double-opening by different processes\n    if(boost::filesystem::exists(filepath))\n",
     "    constexpr bool s2WithReplays = false;\n    if(!s2WithReplays || boost::filesystem::exists(filepath))\n"),
    ("libs/s25main/network/GameClient.cpp",
     "        LOG.write(_(\"Replayfile couldn't be opened. No replay will be recorded\\n\"));\n",
     ""),
    # Two log lines for each game step, 87 % of the log.
    ("libs/s25main/network/GameMessages.h",
     '        LOG.writeToFile(">>> NMS_NWF_DONE(%d, %d, %d)\\n") % gf % gf_length % nextNWF;\n',
     ""),
    ("libs/s25main/network/GameMessages.h",
     '        LOG.writeToFile("<<< NMS_NWF_DONE(%d, %d, %d)\\n") % gf % gf_length % nextNWF;\n',
     ""),
    # One array of strings instead of a copy in each of the 27 files that include it.
    ("libs/rttrConfig/src/files.h",
     "const std::array<const std::string, 21> LOAD_SCREENS",
     "inline const std::array<const std::string, 21> LOAD_SCREENS"),
]
