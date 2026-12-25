// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See s2_script.h.

#include "s2_script.h"

#include "s2_keys.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace {
bool number(const std::string& text, long& value, std::string& unit)
{
    char* end = nullptr;
    value = std::strtol(text.c_str(), &end, 10);
    unit = end;
    return end != text.c_str() && value >= 0 && value <= 100000000;
}

bool keyOfName(std::string name, KeyEvent& ke)
{
    ke = KeyEvent();
    for(size_t plus = name.find('+'); plus != std::string::npos && plus > 0 && plus + 1 < name.size(); plus = name.find('+'))
    {
        const std::string mod = name.substr(0, plus);
        if(mod == "alt")
            ke.alt = true;
        else if(mod == "ctrl")
            ke.ctrl = true;
        else if(mod == "shift")
            ke.shift = true;
        else
            return false;
        name.erase(0, plus + 1);
    }
    if(name.size() == 1)
    {
        ke.kt = KeyType::Char;
        ke.c = static_cast<unsigned char>(name[0]);
        return true;
    }
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if(name == "space")
    {
        ke.kt = KeyType::Char;
        ke.c = ' ';
        return true;
    }
    static constexpr std::pair<const char*, KeyType> names[] = {
      {"enter", KeyType::Return},   {"return", KeyType::Return},       {"esc", KeyType::Escape},
      {"escape", KeyType::Escape},  {"tab", KeyType::Tab},             {"backspace", KeyType::Backspace},
      {"delete", KeyType::Delete},  {"home", KeyType::Home},           {"end", KeyType::End},
      {"left", KeyType::Left},      {"right", KeyType::Right},         {"up", KeyType::Up},
      {"down", KeyType::Down},      {"f1", KeyType::F1},               {"f2", KeyType::F2},
      {"f3", KeyType::F3},          {"f4", KeyType::F4},               {"f5", KeyType::F5},
      {"f6", KeyType::F6},          {"f7", KeyType::F7},               {"f8", KeyType::F8},
      {"f9", KeyType::F9},          {"f10", KeyType::F10},             {"f11", KeyType::F11},
      {"f12", KeyType::F12},        {"shift", KeyType::Shift},         {"print", KeyType::Print},
    };
    for(const auto& n : names)
    {
        if(name == n.first)
        {
            ke.kt = n.second;
            return true;
        }
    }
    return false;
}
} // namespace

bool S2Script::command(const std::string& line)
{
    std::istringstream in(line);
    std::string word, a, b, more, unit;
    in >> word;
    long x = 0, y = 0;
    if(word == "text")
    {
        const size_t from = line.find("text") + 5;
        for(size_t i = from; i < line.size(); ++i)
        {
            Step s(What::Key);
            s.key.kt = KeyType::Char;
            s.key.c = static_cast<unsigned char>(line[i]);
            steps_.push_back(s);
        }
        return from < line.size();
    }
    if(word == "log")
    {
        Step s(What::Log);
        s.text = line.substr(3);
        steps_.push_back(s);
        return true;
    }
    in >> a >> b >> more;
    if(!more.empty())
        return false;
    if(word == "wait")
    {
        if(!number(a, x, unit) || !b.empty() || (!unit.empty() && unit != "s" && unit != "ms"))
            return false;
        Step s(What::Wait);
        if(unit.empty())
            s.x = static_cast<int>(x);
        else
            s.y = static_cast<int>(unit == "s" ? std::min(x, 100000L) * 1000 : x);
        steps_.push_back(s);
    } else if(word == "move" || word == "click" || word == "rclick" || word == "dblclick" || word == "down"
              || word == "up")
    {
        const bool hasPlace = !a.empty();
        if(hasPlace)
        {
            if(!number(a, x, unit) || !unit.empty() || !number(b, y, unit) || !unit.empty())
                return false;
            Step s(What::Move);
            s.x = static_cast<int>(x);
            s.y = static_cast<int>(y);
            steps_.push_back(s);
        }
        if(word == "move")
            return hasPlace;
        for(int times = word == "dblclick" ? 2 : 1; times > 0; --times)
        {
            for(const What w : {What::Down, What::Up})
            {
                if(word == (w == What::Down ? "up" : "down"))
                    continue;
                Step s(w);
                s.button = word == "rclick" ? 1 : 0;
                steps_.push_back(s);
            }
        }
    } else if(word == "key")
    {
        Step s(What::Key);
        if(!b.empty() || !keyOfName(a, s.key))
            return false;
        steps_.push_back(s);
    } else if(word == "shot")
    {
        Step s(What::Shot);
        // The name becomes a file name, with an end of its own.
        if(a.size() > 4 && (a.compare(a.size() - 4, 4, ".ppm") == 0 || a.compare(a.size() - 4, 4, ".bmp") == 0))
            a.resize(a.size() - 4);
        for(const char c : a)
            s.text += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' ? c : '_';
        steps_.push_back(s);
        return b.empty();
    } else if(word == "quit")
        steps_.push_back(Step(What::Quit));
    else
        return false;
    return true;
}

bool S2Script::parse(const std::string& text)
{
    size_t at = 0;
    while(at < text.size())
    {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if(!line.empty() && line.back() == '\r')
            line.pop_back();
        const size_t first = line.find_first_not_of(" \t");
        if(first == std::string::npos || line[first] == '#')
            continue;
        if(!command(line.substr(first)) && error_.empty())
            error_ = line;
    }
    return error_.empty();
}

bool S2Script::step(int64_t nowUs, S2Keys& keys, void (*save)(const char* name), void (*note)(const char* words))
{
    if(next_ >= steps_.size())
        return false;
    if(waitPictures_ > 0)
    {
        --waitPictures_;
        return true;
    }
    if(nowUs < waitUntil_)
        return true;
    const Step& s = steps_[next_++];
    switch(s.what)
    {
        case What::Wait:
            waitPictures_ = std::max(s.x - 1, 0); // this one is the first
            waitUntil_ = nowUs + s.y * 1000LL;
            break;
        case What::Move: keys.pointerTo(Position(s.x, s.y)); break;
        case What::Down: keys.button(static_cast<S2Keys::Button>(s.button), true); break;
        case What::Up: keys.button(static_cast<S2Keys::Button>(s.button), false); break;
        case What::Key: keys.send(s.key); break;
        case What::Shot: save(s.text.c_str()); break;
        case What::Log: note(s.text.c_str()); break;
        case What::Quit: next_ = steps_.size(); return false;
    }
    return true;
}
