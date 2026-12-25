// Copyright (C) 2005 - 2024 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: the game data is written as it is and unpacked while it is read, without a second copy,
// and a new file takes the place of the old one only when it is complete.

#include "Savegame.h"
#include "gameTypes/CompressedData.h"
#include "read_file.h"
#include "s25util/BinaryFile.h"
#include "s25util/Log.h"
#include <boost/filesystem/operations.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <new>
#include <stdexcept>

std::string Savegame::getSignature() const
{
    return "RTTRSV";
}

uint8_t Savegame::getLatestMinorVersion() const
{
    // 4.1: Portraits support
    return 1;
}

uint8_t Savegame::getLatestMajorVersion() const
{
    // Note: If you increase the version, reset currentGameDataVersion in SerializedGameData.cpp (see note there)
    // Note2: Also remove the workaround for the team in BasePlayerInfo & CompressedFlag here
    // Search for "TODO(Savegame)" when increasing this (breaking Savegame compatibility)
    return 4; // SaveGameVersion -- Updater signature, do NOT remove
}

//////////////////////////////////////////////////////////////////////////

Savegame::Savegame() : start_gf(0) {}

Savegame::~Savegame() = default;

bool Savegame::save(const boost::filesystem::path& filepath, const std::string& mapName)
{
    // After a power cut either the old or the new file is there
    boost::filesystem::path tmpPath = filepath;
    tmpPath += ".tmp";
    boost::system::error_code ec;
    bool complete = false;
    const auto start = std::chrono::steady_clock::now();
    try
    {
        BinaryFile file;
        // The callers show the text of an exception, not a result of false
        if(!file.open(tmpPath, OpenFileMode::Write))
            throw std::runtime_error("Could not open " + tmpPath.string());
        writeAllHeaderData(file, mapName);
        writePlayerData(file);
        writeGGS(file);
        file.writeUnsignedInt(sgd.getLength()); // see writeGameData()
        file.seek(0, SEEK_END);
        const auto fileSize = file.tell() + sgd.getLength();
        file.close();
        // BinaryFile writes 0.3 MB a second on the badge
        if(!s2AppendTo(tmpPath.string().c_str(), sgd.getData(), sgd.getLength()))
            throw std::runtime_error("Unknown error during writing " + tmpPath.string());
        // The last bytes are written by close, which does not tell about errors
        if(boost::filesystem::file_size(tmpPath, ec) != fileSize || ec)
            throw std::runtime_error("Unknown error during writing " + tmpPath.string());
        complete = true;
        // FAT can't rename to a file that exists
        boost::filesystem::remove(filepath, ec);
        boost::filesystem::rename(tmpPath, filepath);
        LOG.write("Savegame: %1% bytes written in %2% ms\n") % fileSize
          % std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    } catch(const std::exception&)
    {
        // Keep complete data if the old file is gone
        if(!complete || boost::filesystem::exists(filepath, ec))
            boost::filesystem::remove(tmpPath, ec);
        throw;
    }
    return true;
}

bool Savegame::save(BinaryFile& file, const std::string& mapName)
{
    writeAllHeaderData(file, mapName);
    writePlayerData(file);
    writeGGS(file);
    writeGameData(file);

    return true;
}

bool Savegame::load(const boost::filesystem::path& filePath, const SaveGameDataToLoad what)
{
    BinaryFile file;

    return file.open(filePath, OpenFileMode::Read) && load(file, what);
}

bool Savegame::load(BinaryFile& file, const SaveGameDataToLoad what)
{
    try
    {
        clearPlayers();
        sgd.clear();
        if(!readAllHeaderData(file))
            return false;

        if(what == SaveGameDataToLoad::Header)
            return true;

        readPlayerData(file);
        readGGS(file);

        if(what == SaveGameDataToLoad::HeaderAndSettings)
            return true;

        readGameData(file);
    } catch(const std::bad_alloc&)
    {
        sgd.clear();
        lastErrorMsg = "Not enough memory";
        return false;
    } catch(const std::exception& e)
    {
        sgd.clear();
        lastErrorMsg = e.what();
        return false;
    }

    return true;
}

void Savegame::writeExtHeader(BinaryFile& file, const std::string& mapName)
{
    SavedFile::writeExtHeader(file, mapName);
    file.writeUnsignedInt(start_gf);
}

bool Savegame::readExtHeader(BinaryFile& file)
{
    if(!SavedFile::readExtHeader(file))
        return false;
    start_gf = file.readUnsignedInt();
    return true;
}

void Savegame::writeGameData(BinaryFile& file)
{
    // Not compressed: that costs time and 1.2 MB of memory, and the card has room. A length in the place of the
    // compressed flag is what old savegames have. Upstream reads it too.
    file.writeUnsignedInt(sgd.getLength());
    constexpr unsigned pieceSize = 16 * 1024;
    for(unsigned pos = 0; pos < sgd.getLength(); pos += pieceSize)
        file.writeRawData(sgd.getData() + pos, std::min(pieceSize, sgd.getLength() - pos));
}

bool Savegame::readGameData(BinaryFile& file)
{
    sgd.clear();
    const auto compressedFlagOrSize = file.readUnsignedInt();
    // A damaged length must not ask for more memory than there is
    const auto pos = file.tell();
    file.seek(0, SEEK_END);
    const auto bytesInFile = file.tell() - pos;
    file.seek(pos, SEEK_SET);
    constexpr unsigned maxLength = 64u << 20;
    if(compressedFlagOrSize == 1u)
    {
        const auto uncompressedLength = file.readUnsignedInt();
        auto bytesLeft = file.readUnsignedInt();
        if(uncompressedLength > maxLength || bytesLeft > bytesInFile - 8u)
            throw std::runtime_error("The savegame is damaged");
        sgd.reserve(uncompressedLength);
        CompressedData::decompress(
          [&file, &bytesLeft](char* buffer, size_t size) {
              size = std::min<size_t>(size, bytesLeft);
              file.readRawData(buffer, size);
              bytesLeft -= size;
              return size;
          },
          [this](const char* data, size_t size) { sgd.pushRawData(data, size); }, uncompressedLength);
        file.seek(bytesLeft, SEEK_CUR);
    } else
    { // Old savegames have a size here which is always bigger than 1
        if(compressedFlagOrSize < 1u || compressedFlagOrSize > bytesInFile)
            throw std::runtime_error("The savegame is damaged");
        if(!s2ReadFrom(file.getFilePath().string().c_str(), file.tell(), sgd.getDataWritable(compressedFlagOrSize),
                       compressedFlagOrSize))
            throw std::runtime_error("Unknown error during reading " + file.getFilePath().string());
        file.seek(compressedFlagOrSize, SEEK_CUR);
    }
    return true;
}
