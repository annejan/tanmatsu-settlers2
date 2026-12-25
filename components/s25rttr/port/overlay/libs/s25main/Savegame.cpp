// Copyright (C) 2005 - 2024 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: the game data is compressed while it is written and read, without a second copy, and a
// new file takes the place of the old one only when it is complete.

#include "Savegame.h"
#include "gameTypes/CompressedData.h"
#include "s25util/BinaryFile.h"
#include <boost/filesystem/operations.hpp>
#include <algorithm>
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
    try
    {
        BinaryFile file;
        // The callers show the text of an exception, not a result of false
        if(!file.open(tmpPath, OpenFileMode::Write))
            throw std::runtime_error("Could not open " + tmpPath.string());
        save(file, mapName);
        file.seek(0, SEEK_END);
        const auto fileSize = file.tell();
        file.close();
        // The last bytes are written by close, which does not tell about errors
        if(boost::filesystem::file_size(tmpPath, ec) != fileSize || ec)
            throw std::runtime_error("Unknown error during writing " + tmpPath.string());
        complete = true;
        // FAT can't rename to a file that exists
        boost::filesystem::remove(filepath, ec);
        boost::filesystem::rename(tmpPath, filepath);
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
    file.writeUnsignedInt(1); // Compressed flag for compatibility
    file.writeUnsignedInt(sgd.getLength());
    const auto lengthPos = file.tell();
    file.writeUnsignedInt(0); // Compressed length, not known yet

    unsigned pos = 0, compressedLength = 0;
    CompressedData::compress(
      [this, &pos](char* buffer, size_t size) {
          size = std::min<size_t>(size, sgd.getLength() - pos);
          std::copy_n(sgd.getData() + pos, size, buffer);
          pos += size;
          return size;
      },
      [&file, &compressedLength](const char* data, size_t size) {
          file.writeRawData(data, size);
          compressedLength += size;
      });

    file.seek(lengthPos, SEEK_SET);
    file.writeUnsignedInt(compressedLength);
    file.seek(0, SEEK_END);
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
        file.readRawData(sgd.getDataWritable(compressedFlagOrSize), compressedFlagOrSize);
    }
    return true;
}
