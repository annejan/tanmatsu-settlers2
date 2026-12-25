// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// For the tests on the PC only: as much of ESP-IDF as they need.
#pragma once
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define esp_err_to_name(e) ((e) == ESP_OK ? "ESP_OK" : "error")
