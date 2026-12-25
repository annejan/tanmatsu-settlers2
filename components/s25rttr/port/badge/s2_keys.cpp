// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See s2_keys.h. The rules for the engine's events are those of upstream's
// extras/videoDrivers/SDL2/VideoSDL2.cpp, messageLoop().

#include "s2_keys.h"

#include "bsp/input.h"
#include "driver/VideoDriverLoaderInterface.h"
#include <algorithm>

namespace {
// Codes 0x02 to 0x53 of PC set 1 on a US keyboard, without and with Shift.
// A space: the key has no character.
constexpr char plainKeys[] = "1234567890-=  qwertyuiop[]  asdfghjkl;'` \\zxcvbnm,./ *               789-456+1230.";
constexpr char shiftKeys[] = "!@#$%^&*()_+  QWERTYUIOP{}  ASDFGHJKL:\"~ |ZXCVBNM<>? *               789-456+1230.";
static_assert(sizeof(plainKeys) == 0x53 - 0x02 + 2 && sizeof(shiftKeys) == sizeof(plainKeys));

struct SpecialKey
{
    uint16_t code;
    KeyType plain, withFn;
};
constexpr SpecialKey specialKeys[] = {
  {BSP_INPUT_SCANCODE_ESC, KeyType::Escape, KeyType::Escape},
  {BSP_INPUT_SCANCODE_ENTER, KeyType::Return, KeyType::Return},
  {BSP_INPUT_SCANCODE_ESCAPED_KPENTER, KeyType::Return, KeyType::Return},
  {BSP_INPUT_SCANCODE_TAB, KeyType::Tab, KeyType::Tab},
  {BSP_INPUT_SCANCODE_BACKSPACE, KeyType::Backspace, KeyType::Delete},
  {BSP_INPUT_SCANCODE_ESCAPED_GREY_DEL, KeyType::Delete, KeyType::Delete},
  {BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME, KeyType::Home, KeyType::Home},
  {BSP_INPUT_SCANCODE_ESCAPED_GREY_END, KeyType::End, KeyType::End},
  {BSP_INPUT_SCANCODE_F1, KeyType::Invalid, KeyType::F7},
  {BSP_INPUT_SCANCODE_F2, KeyType::F2, KeyType::F8},
  {BSP_INPUT_SCANCODE_F3, KeyType::F3, KeyType::F9},
  {BSP_INPUT_SCANCODE_F4, KeyType::F4, KeyType::F10},
  {BSP_INPUT_SCANCODE_F5, KeyType::F12, KeyType::F11},
  {BSP_INPUT_SCANCODE_F6, KeyType::F10, KeyType::F12},
  {BSP_INPUT_SCANCODE_F7, KeyType::F7, KeyType::F7},
  {BSP_INPUT_SCANCODE_F8, KeyType::F8, KeyType::F8},
  {BSP_INPUT_SCANCODE_F9, KeyType::F9, KeyType::F9},
  {BSP_INPUT_SCANCODE_F10, KeyType::F10, KeyType::F10},
  {BSP_INPUT_SCANCODE_F11, KeyType::F11, KeyType::F11},
  {BSP_INPUT_SCANCODE_F12, KeyType::F12, KeyType::F12},
};

constexpr int64_t repeatFirstUs = 400000, repeatNextUs = 50000;

// The pointer's speed in pixels a second after it moved for this long.
int32_t pointerSpeed(int64_t heldUs)
{
    return heldUs < 250000 ? 125 : (heldUs < 700000 ? 312 : (heldUs < 1500000 ? 562 : 875));
}
} // namespace

KeyEvent S2Keys::modifiers() const
{
    KeyEvent ke;
    ke.shift = shift_[0] || shift_[1];
    ke.ctrl = ctrl_[0] || ctrl_[1];
    ke.alt = alt_[0] || alt_[1];
    return ke;
}

void S2Keys::send(KeyEvent ke)
{
    engine_.msgKeyDown(ke);
}

bool S2Keys::takeFrameRateKey()
{
    const bool pressed = frameRateKey_;
    frameRateKey_ = false;
    return pressed;
}

void S2Keys::pointerTo(Position pos)
{
    pos.x = std::clamp(pos.x, 0, width_ - 1);
    pos.y = std::clamp(pos.y, 0, height_ - 1);
    if(pos == mouse_.pos)
        return;
    mouse_.pos = pos;
    engine_.msgMouseMove(mouse_);
}

void S2Keys::pointerBy(int dx, int dy)
{
    pointerTo(Position(mouse_.pos.x + dx, mouse_.pos.y + dy));
}

void S2Keys::button(Button which, bool pressed)
{
    switch(which)
    {
        case Left:
            mouse_.ldown = pressed;
            pressed ? engine_.msgLeftDown(mouse_) : engine_.msgLeftUp(mouse_);
            break;
        case Right:
            mouse_.rdown = pressed;
            pressed ? engine_.msgRightDown(mouse_) : engine_.msgRightUp(mouse_);
            break;
        case Middle:
            mouse_.mdown = pressed;
            pressed ? engine_.msgMiddleDown(mouse_) : engine_.msgMiddleUp(mouse_);
            break;
    }
}

// The engine hears of a button when neither the keys nor the USB mouse held
// it before, or neither does any more.
void S2Keys::apply(Button which)
{
    const bool now = keyButton_[which] || usbButton_[which];
    const bool was = which == Left ? mouse_.ldown : (which == Right ? mouse_.rdown : mouse_.mdown);
    if(now != was)
        button(which, now);
}

void S2Keys::leftSpace(bool pressed, int64_t t)
{
    moveKeys(t);
    if(pressed)
        leftSpaceIsMiddle_ = fn_;
    const Button which = leftSpaceIsMiddle_ ? Middle : Left;
    keyButton_[which] = pressed;
    apply(which);
}

void S2Keys::rightSpace(bool pressed, int64_t t)
{
    moveKeys(t);
    keyButton_[Right] = pressed;
    apply(Right);
}

void S2Keys::middleSpace(bool pressed, int64_t t)
{
    moveKeys(t);
    if(!pressed)
        return;
    // As a character: the engine does not look at KeyType::Space.
    KeyEvent ke = modifiers();
    ke.kt = KeyType::Char;
    ke.c = ' ';
    send(ke);
}

void S2Keys::usbMouse(int dx, int dy, int wheel, uint8_t buttons, uint8_t changed, int64_t t)
{
    moveKeys(t);
    if(dx != 0 || dy != 0)
        pointerBy(dx, dy);
    for(const Button b : {Left, Right, Middle})
    {
        const bool was = usbButton_[b], now = (buttons >> b) & 1;
        if(was == now && ((changed >> b) & 1))
        {
            // Down and up again, or up and down, since the last report.
            usbButton_[b] = !now;
            apply(b);
        }
        usbButton_[b] = now;
        apply(b);
    }
    for(; wheel > 0; --wheel)
        engine_.msgWheelUp(mouse_);
    for(; wheel < 0; ++wheel)
        engine_.msgWheelDown(mouse_);
}

void S2Keys::moveKeys(int64_t t)
{
    const int x = arrowDown_[1] - arrowDown_[0], y = arrowDown_[3] - arrowDown_[2];
    if(x == 0 && y == 0)
    {
        movedUntil_ = t;
        return;
    }
    // After a stop of the whole game the pointer does not have to catch up.
    int64_t from = std::max(movedUntil_, t - 3000000);
    int64_t way = 0; // in pixels / 1000000
    while(from < t)
    {
        const int64_t step = std::min<int64_t>(t - from, 16000);
        way += step * pointerSpeed(from - arrowSince_);
        from += step;
    }
    movedUntil_ = std::max(movedUntil_, t);
    const int64_t wx = way * x + restX_, wy = way * y + restY_;
    restX_ = static_cast<int32_t>(wx % 1000000);
    restY_ = static_cast<int32_t>(wy % 1000000);
    const int dx = static_cast<int>(wx / 1000000), dy = static_cast<int>(wy / 1000000);
    if(dx != 0 || dy != 0)
        pointerBy(dx, dy);
}

void S2Keys::arrow(unsigned which, bool pressed, int64_t t)
{
    moveKeys(t);
    // An arrow that went down as a key goes up as a key, whatever Fn does.
    if(pressed)
        arrowIsKey_[which] = fn_;
    if(arrowIsKey_[which])
    {
        static constexpr KeyType types[] = {KeyType::Left, KeyType::Right, KeyType::Up, KeyType::Down};
        if(pressed)
        {
            repeatEvent_ = modifiers();
            repeatEvent_.kt = types[which];
            send(repeatEvent_);
        }
        return;
    }
    if(pressed && !arrowDown_[which])
    {
        if(std::none_of(arrowDown_.begin(), arrowDown_.end(), [](bool b) { return b; }))
        {
            arrowSince_ = movedUntil_ = t;
            restX_ = restY_ = 0;
        }
        // The shortest tap moves by one pixel.
        static constexpr int dirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        pointerBy(dirs[which][0], dirs[which][1]);
    }
    arrowDown_[which] = pressed;
}

void S2Keys::scancode(uint32_t code, int64_t t)
{
    const bool pressed = (code & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0;
    code &= ~static_cast<uint32_t>(BSP_INPUT_SCANCODE_RELEASE_MODIFIER);
    moveKeys(t);
    if(!pressed && code == repeatCode_)
        repeatCode_ = 0;

    int which = -1;
    switch(code)
    {
        case BSP_INPUT_SCANCODE_SPACE: return;
        case BSP_INPUT_SCANCODE_FN: fn_ = pressed; return;
        case BSP_INPUT_SCANCODE_LEFTCTRL: ctrl_[0] = pressed; return;
        case BSP_INPUT_SCANCODE_ESCAPED_RCTRL: ctrl_[1] = pressed; return;
        case BSP_INPUT_SCANCODE_LEFTALT: alt_[0] = pressed; return;
        case BSP_INPUT_SCANCODE_ESCAPED_RALT: alt_[1] = pressed; return;
        case BSP_INPUT_SCANCODE_LEFTSHIFT:
        case BSP_INPUT_SCANCODE_RIGHTSHIFT:
            shift_[code == BSP_INPUT_SCANCODE_RIGHTSHIFT] = pressed;
            if(pressed)
            {
                KeyEvent ke = modifiers();
                ke.kt = KeyType::Shift;
                send(ke);
            }
            return;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT: which = 0; break;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT: which = 1; break;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_UP: which = 2; break;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN: which = 3; break;
        default: break;
    }
    if(which >= 0)
    {
        arrow(which, pressed, t);
        if(pressed && arrowIsKey_[which])
        {
            repeatCode_ = code;
            repeatAt_ = t + repeatFirstUs;
        }
        return;
    }
    if(!pressed)
        return; // the engine has no message for it

    KeyEvent ke = modifiers();
    for(const SpecialKey& k : specialKeys)
    {
        if(k.code != code)
            continue;
        ke.kt = fn_ ? k.withFn : k.plain;
        if(ke.kt == KeyType::Invalid)
        {
            frameRateKey_ = true;
            return;
        }
        send(ke);
        if(ke.kt == KeyType::Backspace || ke.kt == KeyType::Delete)
        {
            repeatEvent_ = ke;
            repeatCode_ = code;
            repeatAt_ = t + repeatFirstUs;
        }
        return;
    }

    char c = ' ';
    if(code == BSP_INPUT_SCANCODE_ESCAPED_GREY_KPSLASH)
        c = '/';
    else if(code >= 0x02 && code <= 0x53)
        c = (ke.shift ? shiftKeys : plainKeys)[code - 0x02];
    if(ke.ctrl || ke.alt)
    {
        // Shortcuts: only letters, and always the small one.
        if(code >= 0x10 && code <= 0x32)
            c = plainKeys[code - 0x02];
        if(c < 'a' || c > 'z')
            return;
    }
    if(c == ' ')
        return;
    ke.kt = KeyType::Char;
    ke.c = static_cast<unsigned char>(c);
    send(ke);
}

void S2Keys::update(int64_t t)
{
    moveKeys(t);
    // One repeat a picture at most: a slow picture must not send a burst.
    if(repeatCode_ != 0 && t >= repeatAt_)
    {
        repeatAt_ = t + repeatNextUs;
        send(repeatEvent_);
    }
}

void S2Keys::releaseAll()
{
    fn_ = false;
    shift_ = ctrl_ = alt_ = {};
    arrowDown_ = arrowIsKey_ = {};
    repeatCode_ = 0;
    keyButton_ = usbButton_ = {};
    for(const Button b : {Left, Right, Middle})
        apply(b);
}
