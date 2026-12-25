// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: see FileWriter.h

#include "FileWriter.h"
#include <cerrno>
#include <fcntl.h>
#include <stdexcept>
#include <unistd.h>

FileWriter::FileWriter(const boost::filesystem::path& filePath)
    : fd_(::open(filePath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666)), lastWrite_(std::chrono::steady_clock::now())
{
    if(fd_ < 0)
        throw std::runtime_error(std::string("Could not open ") + filePath.string() + " for writing");
}

FileWriter::~FileWriter()
{
    flush();
    ::close(fd_);
}

void FileWriter::writeText(const std::string& txt, unsigned /*color*/)
{
    // Some callers write one line in pieces, and s25util::error() is a text like any other.
    constexpr size_t maxPending = 8 * 1024;
    pending_ += txt;
    if(pending_.size() >= maxPending || txt.find("ERROR") != std::string::npos || txt.find("rror:") != std::string::npos)
        flush();
    else
        tick();
}

void FileWriter::tick()
{
    if(!pending_.empty() && std::chrono::steady_clock::now() - lastWrite_ >= std::chrono::seconds(1))
        flush();
}

void FileWriter::flush()
{
    size_t done = 0;
    while(done < pending_.size())
    {
        const ssize_t n = ::write(fd_, pending_.data() + done, pending_.size() - done);
        if(n > 0)
            done += static_cast<size_t>(n);
        else if(n == 0 || errno != EINTR)
            break; // A full card must not stop the game: the text is lost.
    }
    // FAT writes the file's length to the card only here: without it a crash leaves an empty file.
    if(done)
        ::fsync(fd_);
    pending_.clear();
    lastWrite_ = std::chrono::steady_clock::now();
}
