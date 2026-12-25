// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The search for games in the local network, without a network.
#include "s25util/LANDiscoveryClient.h"
#include "s25util/LANDiscoveryService.h"
LANDiscoveryBase::Magic_t LANDiscoveryBase::Config::makeMagic(const std::string&) { return {}; }
LANDiscoveryBase::LANDiscoveryBase(const Config& c, bool s) : config(c), isServer(s) {}
LANDiscoveryService::LANDiscoveryService(const Config& c) : LANDiscoveryBase(c, true) {}
LANDiscoveryService::~LANDiscoveryService() {}
void LANDiscoveryService::setPayload(const void*, size_t) {}
bool LANDiscoveryService::start() { return true; }
void LANDiscoveryService::stop() {}
void LANDiscoveryService::run() {}
