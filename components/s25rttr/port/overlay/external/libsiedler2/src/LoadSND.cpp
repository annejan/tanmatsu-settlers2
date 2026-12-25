// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// In place of external/libsiedler2/src/LoadSND.cpp.
// An Ogg file is not read: the item holds the path of the file, and the audio
// driver streams it from the card (AudioTanmatsu::loadMusic).
#include "Archiv.h"
#include "ArchivItem_Sound.h"
#include "ErrorCodes.h"
#include "IAllocator.h"
#include "libsiedler2.h"
#include "prototypen.h"
#include <boost/filesystem/operations.hpp>
#include <boost/filesystem/path.hpp>
#include <sstream>

int libsiedler2::loader::loadSND(const boost::filesystem::path& filepath, Archiv& items)
{
    const std::string ext = filepath.extension().string();
    if(ext != ".ogg" && ext != ".OGG" && ext != ".Ogg")
        return ErrorCode::UNSUPPORTED_FORMAT;
    if(!boost::filesystem::exists(filepath))
        return ErrorCode::FILE_NOT_FOUND;
    auto sound = getAllocator().create<ArchivItem_Sound>(BobType::Sound, SoundType::OGG);
    const std::string name = filepath.string();
    std::istringstream in(name);
    if(int ec = sound->load(in, static_cast<uint32_t>(name.size())))
        return ec;
    items.clear();
    items.push(std::move(sound));
    return ErrorCode::NONE;
}
