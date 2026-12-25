// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// kaguya only prints the name: the mangled one will do. Saves the demangler.
#include <cstdlib>
#include <cstring>
extern "C" char* __wrap___cxa_demangle(const char* n, char*, size_t*, int* st)
{
    if(st) *st = 0;
    char* r = static_cast<char*>(malloc(strlen(n) + 1));
    return r ? strcpy(r, n) : r;
}
