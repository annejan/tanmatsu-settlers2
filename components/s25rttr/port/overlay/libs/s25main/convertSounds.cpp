// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// In place of libs/s25main/convertSounds.cpp (no libsamplerate).
// Only the rate goes into the header; the mixer resamples while it plays.
#include "convertSounds.h"
#include <libsiedler2/Archiv.h>
#include <libsiedler2/ArchivItem_Sound_Wave.h>
#include <libsiedler2/loadMapping.h>
#include <s25util/StringConversion.h>
#include <stdexcept>

void convertSounds(libsiedler2::Archiv& sounds, const boost::filesystem::path& scriptPath)
{
    libsiedler2::loadMapping(scriptPath, [&sounds](unsigned idx, const std::string& sFrequency) {
        auto* sound = dynamic_cast<libsiedler2::ArchivItem_Sound_Wave*>(sounds[idx]);
        if(!sound)
            throw std::runtime_error("No wave sound at index " + std::to_string(idx));
        auto header = sound->getHeader();
        header.samplesPerSec = s25util::fromStringClassic<unsigned>(sFrequency);
        header.bytesPerSec = header.samplesPerSec * header.frameSize;
        sound->setHeader(header);
    });
}
