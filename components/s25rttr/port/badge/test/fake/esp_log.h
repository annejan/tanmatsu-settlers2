// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// For the tests on the PC only: as much of ESP-IDF as they need.
#pragma once
#include <stdio.h>
#define ESP_LOGE(tag, ...) (fprintf(stderr, "E %s: ", tag), fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#define ESP_LOGW ESP_LOGE
#define ESP_LOGI ESP_LOGE
