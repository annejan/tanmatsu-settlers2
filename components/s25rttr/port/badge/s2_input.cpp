// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// From the badge to s2_keys.cpp. The BSP's input queue has 32 places, what
// does not fit is lost, and one step of the game can take a second: a task
// takes the events at once, notes the time, and keeps them for the game.

#include "s2_badge.h"
#include "s2_keys.h"

#include "bsp/input.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "network/GameClient.h"
#include "tpk_audio.h"
#include "usb_mouse.h"
#include <atomic>

namespace {
const char TAG[] = "s2-input";

enum class Kind : uint8_t
{
    Scancode,
    LeftSpace,
    MiddleSpace,
    RightSpace,
    VolumeUp,
    VolumeDown,
    Power,
    Mouse
};
struct Item
{
    int64_t t;
    uint32_t code; // Scancode: the BSP's code. The others: 1 is pressed
    int16_t dx, dy;
    int8_t wheel;
    uint8_t buttons, changed;
    Kind kind;
};

constexpr unsigned places = 256;
QueueHandle_t items;
std::atomic<TaskHandle_t> task{nullptr};
std::atomic<bool> stopping{false}, lost{false};
// Presses of the power button that the game has not seen yet.
std::atomic<int> powerPresses{0};
// Game task only.
bool leaving = false;
int64_t askedAt = -60000000;

void put(const Item& item)
{
    if(xQueueSend(items, &item, 0) != pdTRUE)
        lost = true;
}

bool translate(const bsp_input_event_t& event, Item& item)
{
    switch(event.type)
    {
        case INPUT_EVENT_TYPE_SCANCODE:
            item.kind = Kind::Scancode;
            item.code = event.args_scancode.scancode;
            return true;
        case INPUT_EVENT_TYPE_NAVIGATION:
            item.code = event.args_navigation.state;
            switch(event.args_navigation.key)
            {
                case BSP_INPUT_NAVIGATION_KEY_SPACE_L: item.kind = Kind::LeftSpace; return true;
                case BSP_INPUT_NAVIGATION_KEY_SPACE_M: item.kind = Kind::MiddleSpace; return true;
                case BSP_INPUT_NAVIGATION_KEY_SPACE_R: item.kind = Kind::RightSpace; return true;
                case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP: item.kind = Kind::VolumeUp; return item.code != 0;
                case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN: item.kind = Kind::VolumeDown; return item.code != 0;
                default: return false;
            }
        case INPUT_EVENT_TYPE_ACTION:
            item.kind = Kind::Power;
            return event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event.args_action.state;
        default: return false;
    }
}

void inputTask(void* arg)
{
    const auto source = static_cast<QueueHandle_t>(arg);
    int moveX = 0, moveY = 0; // of the mouse, not in the queue yet
    while(!stopping)
    {
        bsp_input_event_t event;
        const bool got = xQueueReceive(source, &event, pdMS_TO_TICKS(8)) == pdTRUE;
        Item item{};
        item.t = esp_timer_get_time();
        if(got && translate(event, item))
        {
#ifndef S2_RELEASE
            s2_autotest_person();
#endif
            // The second press while the first is not answered: the game
            // hangs, or loads for a long time.
            if(item.kind == Kind::Power && ++powerPresses > 1)
                s2_leave_now();
            put(item);
        }
        int dx, dy, wheel;
        uint8_t buttons, changed;
        if(usb_mouse_poll(&dx, &dy, &wheel, &buttons, &changed))
        {
            moveX += dx;
            moveY += dy;
            // The mouse sends 125 reports a second. When the game does not
            // take them, the movement is added up; a click gets its place.
            static uint8_t lastButtons;
            if(changed != 0 || wheel != 0 || buttons != lastButtons || uxQueueSpacesAvailable(items) > places / 2)
            {
                item.kind = Kind::Mouse;
                item.dx = static_cast<int16_t>(moveX);
                item.dy = static_cast<int16_t>(moveY);
                item.wheel = static_cast<int8_t>(wheel);
                item.buttons = lastButtons = buttons;
                item.changed = changed;
#ifndef S2_RELEASE
                if(changed != 0)
                    s2_autotest_person();
#endif
                put(item);
                moveX = moveY = 0;
            }
        }
    }
    task = nullptr;
    vTaskDelete(nullptr);
}

// The power button. In a running game the first press asks, as Alt+Q does:
// a game that is not saved would be gone. A press soon after it, or the first
// one in a menu, ends the main loop the normal way, which writes the settings.
void powerButton(S2Keys& keys)
{
    powerPresses = 0;
    const int64_t now = esp_timer_get_time();
    if(now - askedAt > 10000000 && GAMECLIENT.getState() == ClientState::Game)
    {
        askedAt = now;
        KeyEvent ke(U'q');
        ke.alt = true;
        keys.send(ke);
        return;
    }
    leaving = true;
}
} // namespace

void s2_input_start()
{
    QueueHandle_t source = nullptr;
    if(bsp_input_get_queue(&source) != ESP_OK || source == nullptr)
    {
        ESP_LOGE(TAG, "No input queue");
        return;
    }
    items = xQueueCreateWithCaps(places, sizeof(Item), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    TaskHandle_t handle = nullptr;
    if(items == nullptr || xTaskCreatePinnedToCore(inputTask, "s2-input", 3072, source, 6, &handle, 1) != pdPASS)
    {
        ESP_LOGE(TAG, "The input task did not start");
        return;
    }
    task = handle;
    usb_mouse_start();
}

void s2_input_stop()
{
    stopping = true;
    for(int i = 0; i < 20 && task != nullptr; ++i)
        vTaskDelay(pdMS_TO_TICKS(10));
}

bool s2_input_pump(S2Keys& keys)
{
    if(lost.exchange(false))
    {
        ESP_LOGW(TAG, "Input events were lost: all keys go up");
        keys.releaseAll();
    }
    Item item;
    // Not more than there is room for: a stuck source must not hold the game.
    for(unsigned n = 0; items != nullptr && n < places && xQueueReceive(items, &item, 0) == pdTRUE; ++n)
    {
        switch(item.kind)
        {
            case Kind::Scancode: keys.scancode(item.code, item.t); break;
            case Kind::LeftSpace: keys.leftSpace(item.code != 0, item.t); break;
            case Kind::MiddleSpace: keys.middleSpace(item.code != 0, item.t); break;
            case Kind::RightSpace: keys.rightSpace(item.code != 0, item.t); break;
            case Kind::VolumeUp: tpk_audio_set_volume(tpk_audio_get_volume() + 5); break;
            case Kind::VolumeDown: tpk_audio_set_volume(tpk_audio_get_volume() - 5); break;
            case Kind::Power: powerButton(keys); break;
            case Kind::Mouse:
                keys.usbMouse(item.dx, item.dy, item.wheel, item.buttons, item.changed, item.t);
                break;
        }
    }
    keys.update(esp_timer_get_time());
    if(keys.takeFrameRateKey())
        s2_video_toggle_fps();
    return !leaving;
}
