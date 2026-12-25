// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// For the tests on the PC only: as much of ESP-IDF as they need.
#pragma once
#include "FreeRTOS.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef void* TaskHandle_t;
#define pdPASS 1
void vTaskDelay(TickType_t ticks);
int  xTaskCreatePinnedToCore(void (*task)(void*), const char* name, uint32_t stack, void* arg, int priority,
                             TaskHandle_t* handle, int core);
#ifdef __cplusplus
}
#endif
