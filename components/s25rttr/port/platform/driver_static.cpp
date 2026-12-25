// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Replaces libs/s25main/drivers/DriverWrapper.cpp: one video and one audio driver, linked in.
#include "drivers/DriverWrapper.h"
#include "driver/VideoInterface.h"
#include "driver/AudioInterface.h"
#include "driver/Interface.h"
void* rttrStaticDriverSymbol(const std::string& n)
{
    if(n == "CreateVideoInstance") return reinterpret_cast<void*>(&CreateVideoInstance);
    if(n == "FreeVideoInstance") return reinterpret_cast<void*>(&FreeVideoInstance);
#ifdef HAVE_AUDIO
    if(n == "CreateAudioInstance") return reinterpret_cast<void*>(&CreateAudioInstance);
    if(n == "FreeAudioInstance") return reinterpret_cast<void*>(&FreeAudioInstance);
#endif
    return nullptr;
}
namespace drivers {
DriverWrapper::DriverWrapper() = default;
DriverWrapper::~DriverWrapper() = default;
void DriverWrapper::unload() { dll.unload(); }
bool DriverWrapper::isLoaded() const { return dll.is_loaded(); }
bool DriverWrapper::load(const DriverType dt, std::string& preference)
{
    const auto list = loadDriverList(dt);
    if(list.empty()) return false;
    dll = boost::dll::shared_library(list.front().getFile());
    preference = list.front().getName();
    return true;
}
std::vector<DriverWrapper::DriverItem> DriverWrapper::loadDriverList(const DriverType dt)
{
#ifndef HAVE_AUDIO
    if(dt == DriverType::Audio) return {};
#endif
    return {DriverItem("built-in", dt == DriverType::Video ? "Tanmatsu video" : "Tanmatsu audio")};
}
} // namespace drivers
