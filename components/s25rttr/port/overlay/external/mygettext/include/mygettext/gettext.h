// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu: the texts are in a Catalog (readCatalog.h)

#pragma once

#include "LocaleInfo.h"
#include "readCatalog.h"
#include <map>
#include <string>

namespace mygettext {

class GetText
{
public:
    GetText();
    ~GetText();

    const char* setCatalogDir(const char* catalog, const char* directory);
    const char* get(const char* text);

    const char* setCatalog(const char* catalog);
    const char* setLocale(const char* locale);
    const char* setCodepage(const char* codepage);

    std::string getCatalogFilePath() const;
    bool loadCatalog();

private:
    void unloadCatalog();

    std::map<std::string, std::string> catalogDirs_;
    std::string catalog_, localeName_;
    LocaleInfo localeInfo_;
    std::string codepage_;
    Catalog entries_;
    bool isLoaded;
};
} // namespace mygettext
