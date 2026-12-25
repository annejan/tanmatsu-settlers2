// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See ../terr_dma.h. One pair of GDMA channels on the AXI bus, as
// esp_async_memcpy() uses it. That function takes one piece of memory at a
// time and wants its address on a cache line; here each line of the picture is
// a piece of its own, at any pixel of the source. So the lists of pieces are
// made here: one for each band of 32 lines. The interrupt at the end of a band
// starts the next one.
//
// The caches: the source is written back where the CPU drew into it. The
// target's lines are thrown out of the cache before the start, and nobody
// touches them until their band is there. A band is a whole number of cache
// lines, so that a sprite in one band does not load the start of the next.
#include "../terr_cache.h"
#include "../terr_dma.h"
#include "esp_attr.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_private/gdma.h"
#include "esp_private/esp_psram_mspi.h"
#include "esp_private/gdma_link.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal/gdma_ll.h"
#include "soc/soc_caps.h"
#include <algorithm>
#include <atomic>
#include <cstring>

namespace terr {
CopyMode copyMode = CopyMode::Overlap;
Stats stats;

namespace {
const char TAG[] = "s2-terrain";
constexpr int BAND = 32, MAX_BANDS = 16;
constexpr size_t LINE = 128;  // of the L2 cache
constexpr size_t BURST = 64;  // as in Shockolate's copy; 128 is the most that PSRAM takes
constexpr int TIMEOUT_MS = 50; // for one band
constexpr int CHECKED = 2;    // the first copies are compared with their source
constexpr size_t KEEP_FREE = 48 * 1024; // of the internal RAM

enum class State : uint8_t
{
    New,
    Ready,
    Broken
};
State state = State::New;
gdma_channel_handle_t tx, rx;
gdma_link_list_handle_t from[MAX_BANDS], to[MAX_BANDS];
SemaphoreHandle_t bandDone;
int checked = 0;

CopyJob job;          // the running or last one
CopyJob listed;       // the source that the lists in `from` are for
int bands = 0;
bool open = false;    // started, and dmaWait() has not returned the last line yet
std::atomic<int> done{0};
std::atomic<bool> running{false}, failed{false};
uint32_t startedAt;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

bool IRAM_ATTR startBand(int band)
{
    return gdma_start(rx, gdma_link_get_head_addr(to[band])) == ESP_OK
           && gdma_start(tx, gdma_link_get_head_addr(from[band])) == ESP_OK;
}

bool IRAM_ATTR giveUp()
{
    failed = true;
    running = false;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(bandDone, &woken);
    return woken == pdTRUE;
}

bool IRAM_ATTR onBand(gdma_channel_handle_t, gdma_event_data_t* event, void*)
{
    bool ok = event->flags.normal_eof && !event->flags.abnormal_eof;
    portENTER_CRITICAL_ISR(&lock);
    if(!running)
    {
        portEXIT_CRITICAL_ISR(&lock);
        return false;
    }
    if(ok)
    {
        const int n = done + 1;
        done = n;
        if(n < bands)
            ok = startBand(n);
        else
        {
            running = false;
            stats.dmaUs += static_cast<uint32_t>(esp_timer_get_time()) - startedAt;
        }
    }
    portEXIT_CRITICAL_ISR(&lock);
    if(!ok)
        return giveUp();
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(bandDone, &woken);
    return woken == pdTRUE;
}

bool IRAM_ATTR onError(gdma_channel_handle_t, gdma_event_data_t*, void*)
{
    return giveUp();
}

void remove()
{
    for(gdma_channel_handle_t* channel : {&tx, &rx})
        if(*channel)
        {
            gdma_disconnect(*channel);
            gdma_del_channel(*channel);
            *channel = nullptr;
        }
    for(int i = 0; i < MAX_BANDS; ++i)
        for(gdma_link_list_handle_t* list : {&from[i], &to[i]})
            if(*list)
            {
                gdma_del_link_list(*list);
                *list = nullptr;
            }
}

/// The channels stay until the program ends
esp_err_t setUp()
{
    // 64 pieces for the source of a band and 16 for its target, 16 bytes each
    constexpr size_t lists = MAX_BANDS * (2 * BAND + 16) * 16;
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) < KEEP_FREE + lists)
        return ESP_ERR_NO_MEM;
    if(!bandDone)
        bandDone = xSemaphoreCreateBinary();
    if(!bandDone)
        return ESP_ERR_NO_MEM;

    const gdma_channel_alloc_config_t channels = {};
    esp_err_t res = gdma_new_axi_channel(&channels, &tx, &rx);
    if(res != ESP_OK)
        return res;
    // The driver leaves this to its caller, see esp_async_memcpy()
    gdma_reset(tx);
    gdma_reset(rx);
    uint32_t free = 0;
    res = gdma_get_free_m2m_trig_id_mask(tx, &free);
    if(res != ESP_OK || !free)
        return res != ESP_OK ? res : ESP_ERR_NOT_FOUND;
    gdma_trigger_t trigger = GDMA_MAKE_TRIGGER(GDMA_TRIG_PERIPH_M2M, 0);
    trigger.instance_id = __builtin_ctz(free);
    // No owner check: the lists of the source are used again as they are while the view stands still
    const gdma_strategy_config_t strategy = {.owner_check = false, .auto_update_desc = false, .eof_till_data_popped = true};
    const gdma_transfer_config_t transfer = {.max_data_burst_size = BURST, .access_ext_mem = true};
    for(const gdma_channel_handle_t channel : {rx, tx})
        if((res = gdma_connect(channel, trigger)) != ESP_OK || (res = gdma_apply_strategy(channel, &strategy)) != ESP_OK
           || (res = gdma_config_transfer(channel, &transfer)) != ESP_OK)
            return res;
    // A line starts at any pixel of the source: 2 bytes. With flash encryption the DMA could not do that.
    // A chip of revision 3.0 may read old data at such places (errata MSPI-750); this build is for chips below 2.0.
    size_t internal = 0, sourceAlign = 0, targetAlign = 0;
    gdma_get_alignment_constraints(tx, &internal, &sourceAlign);
    gdma_get_alignment_constraints(rx, &internal, &targetAlign);
    if(sourceAlign > 2 || targetAlign > LINE)
        return ESP_ERR_NOT_SUPPORTED;

    gdma_link_list_config_t list = {};
    list.item_alignment = GDMA_LL_AXI_DESC_ALIGNMENT;
    for(int i = 0; i < MAX_BANDS; ++i)
    {
        list.num_items = 2 * BAND;
        if((res = gdma_new_link_list(&list, &from[i])) != ESP_OK)
            return res;
        list.num_items = 16;
        if((res = gdma_new_link_list(&list, &to[i])) != ESP_OK)
            return res;
    }
    gdma_rx_event_callbacks_t received = {};
    received.on_recv_eof = onBand;
    received.on_descr_err = onError;
    if((res = gdma_register_rx_event_callbacks(rx, &received, nullptr)) != ESP_OK)
        return res;
    gdma_tx_event_callbacks_t sent = {};
    sent.on_descr_err = onError;
    return gdma_register_tx_event_callbacks(tx, &sent, nullptr);
}

esp_err_t listSource(const CopyJob& j)
{
    static gdma_buffer_mount_config_t pieces[2 * BAND];
    const int first = std::min(j.width, TileCache::W - j.sx);
    for(int band = 0; band < bands; ++band)
    {
        int n = 0;
        for(int y = band * BAND; y < (band + 1) * BAND; ++y)
        {
            uint16_t* line = const_cast<uint16_t*>(j.src) + size_t((j.sy + y) & (TileCache::H - 1)) * TileCache::W;
            pieces[n] = {};
            pieces[n].buffer = line + j.sx;
            pieces[n++].length = size_t(first) * 2;
            if(first == j.width)
                continue;
            pieces[n] = {};
            pieces[n].buffer = line;
            pieces[n++].length = size_t(j.width - first) * 2;
        }
        pieces[n - 1].flags.mark_eof = 1;
        pieces[n - 1].flags.mark_final = GDMA_FINAL_LINK_TO_NULL;
        const esp_err_t res = gdma_link_mount_buffers(from[band], 0, pieces, n, nullptr);
        if(res != ESP_OK)
            return res;
    }
    return ESP_OK;
}

esp_err_t listTarget(const CopyJob& j)
{
    const size_t bytes = size_t(j.stride) * BAND * 2;
    for(int band = 0; band < bands; ++band)
    {
        gdma_buffer_mount_config_t piece = {};
        piece.buffer = j.dst + size_t(band) * BAND * j.stride;
        piece.buffer_alignment = LINE;
        piece.length = bytes;
        piece.flags.mark_final = GDMA_FINAL_LINK_TO_NULL;
        const esp_err_t res = gdma_link_mount_buffers(to[band], 0, &piece, 1, nullptr);
        if(res != ESP_OK)
            return res;
    }
    return ESP_OK;
}

void breakDown(const char* why, esp_err_t res)
{
    ESP_LOGE(TAG, "The CPU copies the terrain from now on: %s (%s)", why, esp_err_to_name(res));
    state = State::Broken;
}

void stop()
{
    portENTER_CRITICAL(&lock);
    running = false;
    portEXIT_CRITICAL(&lock);
    gdma_stop(tx);
    gdma_stop(rx);
    // What the bus has taken arrives before the CPU writes to the same lines
    vTaskDelay(2);
    gdma_reset(tx);
    gdma_reset(rx);
}

int wrongPixels(const CopyJob& j)
{
    int wrong = 0;
    for(int y = 0; y < j.lines; ++y)
    {
        const uint16_t* line = j.src + size_t((j.sy + y) & (TileCache::H - 1)) * TileCache::W;
        for(int x = 0; x < j.width; ++x)
            wrong += j.dst[y * j.stride + x] != line[(j.sx + x) & (TileCache::W - 1)];
    }
    return wrong;
}
} // namespace

bool dmaStart(const CopyJob& j, uint32_t& dirtyRows)
{
    static_assert(TileCache::W * 2 * TileCache::BH % LINE == 0);
    if(copyMode == CopyMode::Cpu || state == State::Broken)
        return false;
    const size_t bandBytes = size_t(j.stride) * BAND * 2;
    if(j.stride != j.width || j.lines % BAND || j.lines / BAND > MAX_BANDS || bandBytes % LINE || bandBytes > 16 * 3968
       || reinterpret_cast<uintptr_t>(j.dst) % LINE || reinterpret_cast<uintptr_t>(j.src) % LINE)
        return false;
    dmaWait(j.lines);
    if(state == State::New)
    {
        const esp_err_t res = setUp();
        if(res != ESP_OK)
        {
            remove();
            breakDown("no DMA", res);
            return false;
        }
        state = State::Ready;
    }
    job = j;
    bands = j.lines / BAND;
    esp_err_t res = ESP_OK;
    if(listed.src != j.src || listed.sx != j.sx || listed.sy != j.sy || listed.width != j.width || listed.lines != j.lines)
    {
        listed = {};
        res = listSource(j);
        if(res == ESP_OK)
            listed = j;
    }
    if(res == ESP_OK)
        res = listTarget(j);
    // In parts, because the interrupts are off during each call
    constexpr size_t rowBytes = size_t(TileCache::W) * TileCache::BH * 2;
    for(int row = 0; row < TileCache::GY && res == ESP_OK; ++row)
        if(dirtyRows >> row & 1)
            res = esp_cache_msync(const_cast<uint16_t*>(j.src) + size_t(row) * rowBytes / 2, rowBytes,
                                  ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    if(res == ESP_OK)
        dirtyRows = 0;
    // What the cache still has of the picture is of an old frame. It is lost
    // here, also when it was never written back (a picture that the panel
    // skipped): the copy writes every pixel.
    for(int band = 0; band < bands && res == ESP_OK; ++band)
        res = esp_cache_msync(j.dst + size_t(band) * bandBytes / 2, bandBytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    if(res != ESP_OK)
    {
        breakDown("not prepared", res);
        return false;
    }

    esp_psram_mspi_mb(); // empty on the P4; the drivers of ESP-IDF have it at these places
    xSemaphoreTake(bandDone, 0);
    done = 0;
    failed = false;
    startedAt = static_cast<uint32_t>(esp_timer_get_time());
    open = running = true;
    if(!startBand(0))
        failed = true; // dmaWait() does the rest
    ++stats.dmaCopies;

    if(checked < CHECKED)
    {
        ++checked;
        dmaWait(j.lines);
        const uint32_t us = static_cast<uint32_t>(esp_timer_get_time()) - startedAt;
        const int wrong = wrongPixels(j);
        ESP_LOGI(TAG, "Terrain by DMA: %u us, %d of %d pixels differ", unsigned(us), wrong, j.width * j.lines);
        if(wrong)
        {
            breakDown("wrong pixels", ESP_FAIL);
            return false;
        }
    }
    return true;
}

int dmaWait(int line)
{
    if(!open)
        return job.lines;
    const int need = std::min((line + BAND - 1) / BAND, bands);
    if(done < need)
    {
        const uint32_t since = nowUs();
        while(done < need && !failed)
        {
            const int before = done;
            if(xSemaphoreTake(bandDone, pdMS_TO_TICKS(TIMEOUT_MS)) != pdTRUE && done == before)
                failed = true;
        }
        stats.waitUs += nowUs() - since;
    }
    if(done < need)
    {
        stop();
        breakDown("the DMA stopped", ESP_ERR_TIMEOUT);
        copyLines(job, done * BAND, job.lines);
        open = false;
        return job.lines;
    }
    const int have = done;
    esp_psram_mspi_mb();
    if(have == bands)
        open = false;
    return have * BAND;
}

Stats takeStats()
{
    portENTER_CRITICAL(&lock);
    const Stats s = stats;
    stats = {};
    portEXIT_CRITICAL(&lock);
    return s;
}

uint32_t nowUs()
{
    return static_cast<uint32_t>(esp_timer_get_time());
}
} // namespace terr
