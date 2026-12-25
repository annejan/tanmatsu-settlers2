// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: upstream writes and flushes each line, about 40
// small writes a second to the SD card while a game runs. This one collects
// the text and writes it once a second, and at once after an error.

#pragma once

#include "TextWriterInterface.h"
#include <boost/filesystem/path.hpp>
#include <chrono>
#include <string>

class FileWriter : public TextWriterInterface
{
    int fd_;
    std::string pending_;
    std::chrono::steady_clock::time_point lastWrite_;

public:
    explicit FileWriter(const boost::filesystem::path& filePath);
    ~FileWriter() override;
    FileWriter(const FileWriter&) = delete;
    FileWriter& operator=(const FileWriter&) = delete;

    void writeText(const std::string& txt, unsigned color) override;
    /// Write what is waiting when the last write is a second ago. The main loop calls this for each picture:
    /// the last lines before a pause must not wait for the next text.
    void tick();
    /// Write what is waiting, down to the card
    void flush();
};
