// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The crash upload of s25main/Debug.cpp (network) is not in the badge build.
#include "Debug.h"
DebugInfo::DebugInfo() {}
DebugInfo::~DebugInfo() {}
bool DebugInfo::sendReplay() { return false; }
bool DebugInfo::sendAsyncLog(const boost::filesystem::path&) { return false; }
