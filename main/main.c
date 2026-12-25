// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Settlers II (Return to the Roots) for the Tanmatsu: brings up the
// badge, reports a crash of the previous run and hands over to the game
// (components/s25rttr/port/badge), which looks for its data on the SD card.
// From tanmatsu-homm2's main.c (f7dba7e).
//
// The order is the port kit's (examples/minimal/main/main.c): the crash
// record first, then the SD log, the build stamp and the report. A run after
// a crash only reports it and goes back to the launcher.

#include <stdio.h>
#include <sys/stat.h>

#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "s2_tanmatsu.h"
#include "tpk_crashlog.h"
#include "tpk_sdlog.h"

static const char TAG[] = "main";

// The engine has 3 files open at most and one folder that it lists. The log
// and the music come on top (docs/scout/platform.md, 7).
#define MAX_FILES 8

// A debug build must not wait for a player who is not there: the badge would
// stay out of reach of badgelink.
#ifdef S2_RELEASE
#define MESSAGE_SECONDS 0  // until a key goes down
#else
#define MESSAGE_SECONDS 20
#endif

// Shows a message until a key goes down, then returns to the launcher.
static void fatal_message(const char* message) {
    ESP_LOGE(TAG, "%s", message);
    tpk_sdlog_flush();
    s2_screen_show(message, "Press any key to return to the launcher");
    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) == ESP_OK) {
        // A key that was down when the game stopped is released about now:
        // that is not an answer. A mouse sends no scancodes.
        vTaskDelay(pdMS_TO_TICKS(500));
        xQueueReset(queue);
        const int64_t start = esp_timer_get_time();
        while (MESSAGE_SECONDS == 0 || esp_timer_get_time() - start < MESSAGE_SECONDS * 1000000LL) {
            bsp_input_event_t event;
            if (xQueueReceive(queue, &event, pdMS_TO_TICKS(500)) != pdTRUE) {
                continue;
            }
            if ((event.type == INPUT_EVENT_TYPE_SCANCODE &&
                 (event.args_scancode.scancode & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0) ||
                (event.type == INPUT_EVENT_TYPE_ACTION && event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
                 event.args_action.state)) {
                break;
            }
        }
    }
    s2_tanmatsu_quit();
}

// The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount_advanced(BSP_STORAGE_TYPE_SDCARD, S2_SD_MOUNT, MAX_FILES, false);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

void app_main(void) {
#ifndef S2_RELEASE
    s2_autotest_guard();
#endif
    // A watchdog reset can come without a record: that run is over too.
    const bool crashed = tpk_crashlog_pending() || tpk_crashlog_previous_reset_crashed();

    // Never erase NVS here: the launcher's settings (WiFi) live in it.
    nvs_flash_init();

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    esp_err_t res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize the BSP: %s", esp_err_to_name(res));
        bsp_device_restart_to_launcher();
        return;
    }

    if (mount_sd_card() != ESP_OK) {
        if (crashed) {
            bsp_device_restart_to_launcher();
        }
        fatal_message("No SD card found.\n\n"
                      "The game needs a card with its files in the folder " S2_FOLDER ".");
        return;
    }

    mkdir(S2_GAME_DIR, 0777);
#ifndef S2_RELEASE
    // No serial console on the Tanmatsu: the log goes to the card.
    tpk_sdlog_start(S2_GAME_DIR "/settlers2-log.txt", S2_GAME_DIR "/settlers2-log.old.txt");
#endif
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);

    // The build stamp changes at every link: it names the build of this log.
    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "settlers2 for Tanmatsu %s, ELF %s", app->version, elf);

    // A crash early in start-up must not take its own report with it.
    tpk_crashlog_report();
    tpk_crashlog_report_stall();
    tpk_sdlog_flush();
    if (crashed) {
        ESP_LOGW(TAG, "The previous run crashed (reset reason %d)", (int)esp_reset_reason());
        // This run only reports the crash of the previous one.
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }

#ifndef S2_RELEASE
    s2_autotest_load();
#endif
    s2_screen_show("Loading...", "Power button: leave the game");
    tpk_sdlog_flush();
    s2_tanmatsu_start(fatal_message);
}
