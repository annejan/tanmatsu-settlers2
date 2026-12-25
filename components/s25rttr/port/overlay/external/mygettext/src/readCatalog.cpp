// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: see readCatalog.h

#include "mygettext/readCatalog.h"
#include <cstring>
#include <stdexcept>

namespace mygettext {

void Catalog::clear()
{
    data_.reset();
    keys_ = values_ = nullptr;
    count_ = 0;
}

void Catalog::load(const std::string& filepath)
{
    clear();
    std::size_t size;
    data_ = s2ReadFile(filepath.c_str(), size);
    if(!data_)
        throw std::runtime_error("Could not read " + filepath);

    // Magic number, revision, number of texts, offset of the keys' table, offset of the translations' table.
    // Little endian, as this processor.
    uint32_t header[5];
    if(size < sizeof(header))
        throw std::runtime_error("Not a valid mo file");
    std::memcpy(header, data_.get(), sizeof(header));
    const uint32_t count = header[2];
    const auto tableFits = [&](uint32_t offset) {
        return offset % alignof(Entry) == 0 && offset <= size && count <= (size - offset) / sizeof(Entry);
    };
    if(header[0] != 0x950412de || !tableFits(header[3]) || !tableFits(header[4]))
        throw std::runtime_error("Not a valid mo file");

    const auto* keys = reinterpret_cast<const Entry*>(data_.get() + header[3]);
    const auto* values = reinterpret_cast<const Entry*>(data_.get() + header[4]);
    const auto textFits = [&](const Entry& e) { return e.offset < size && e.len < size - e.offset && text(e)[e.len] == '\0'; };
    for(uint32_t i = 0; i < count; ++i)
    {
        if(!textFits(keys[i]) || !textFits(values[i]))
            throw std::runtime_error("Damaged mo file");
    }
    keys_ = keys;
    values_ = values;
    count_ = count;
}

const char* Catalog::find(const char* key) const
{
    std::size_t lo = 0, hi = count_;
    while(lo < hi)
    {
        const std::size_t mid = (lo + hi) / 2;
        const int cmp = std::strcmp(key, text(keys_[mid]));
        if(cmp == 0)
            return text(values_[mid]);
        if(cmp < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return nullptr;
}

} // namespace mygettext
