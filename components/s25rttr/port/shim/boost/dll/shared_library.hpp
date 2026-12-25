// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Shim for <boost/dll/shared_library.hpp>: the "library" is this program. Only what the engine calls.
#pragma once
#include <boost/filesystem/path.hpp>
#include <boost/system/error_code.hpp>
#include <string>
void* rttrStaticDriverSymbol(const std::string& name); // port: driver_static.cpp
namespace boost::dll {
namespace load_mode { enum type { rtld_lazy = 0 }; }
class shared_library
{
    void* handle_ = nullptr;
public:
    shared_library() = default;
    template<class... A> explicit shared_library(A&&...) : handle_(this) {}
    shared_library(shared_library&&) = default;
    shared_library& operator=(shared_library&&) = default;
    bool is_loaded() const { return handle_ != nullptr; }
    explicit operator bool() const { return is_loaded(); }
    void unload() { handle_ = nullptr; }
    bool has(const std::string& n) const { return rttrStaticDriverSymbol(n) != nullptr; }
    template<class T> T* get(const std::string& n) const { return reinterpret_cast<T*>(rttrStaticDriverSymbol(n)); }
};
} // namespace boost::dll
