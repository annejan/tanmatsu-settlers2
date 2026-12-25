// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: the catalog stays one block, as it is in the file.
// Upstream copied 1000 texts into a map of strings, with a seek and a read for
// each. The code page is always UTF-8, so iconv is gone too.

#pragma once

#include "read_file.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace mygettext {

class Catalog
{
public:
    /// Throws std::runtime_error when the file is not a valid .mo file
    void load(const std::string& filepath);
    void clear();
    /// The translation, valid until the next load() or clear(), or nullptr
    const char* find(const char* key) const;

private:
    struct Entry
    {
        uint32_t len, offset;
    };
    const char* text(const Entry& e) const { return data_.get() + e.offset; }

    S2FileData data_;
    const Entry* keys_ = nullptr; // sorted by strcmp
    const Entry* values_ = nullptr;
    std::size_t count_ = 0;
};

} // namespace mygettext
