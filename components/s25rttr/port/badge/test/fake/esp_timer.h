// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// For the tests on the PC only: as much of ESP-IDF as they need.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct fake_timer* esp_timer_handle_t;
typedef enum { ESP_TIMER_TASK } esp_timer_dispatch_t;
typedef struct {
    void (*callback)(void* arg);
    void*                arg;
    esp_timer_dispatch_t dispatch_method;
    const char*          name;
    bool                 skip_unhandled_events;
} esp_timer_create_args_t;
int64_t esp_timer_get_time(void);
int     esp_timer_create(const esp_timer_create_args_t* args, esp_timer_handle_t* timer);
int     esp_timer_start_once(esp_timer_handle_t timer, uint64_t us);
int     esp_timer_stop(esp_timer_handle_t timer);
#ifdef __cplusplus
}
#endif
