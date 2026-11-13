// NVS + storage_task (Architecture.md §4.1 step 1, §4.6).
#include "storage.h"

#include <stdbool.h>

#include "app_config.h"
#include "app_ipc.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "storage";

// Written once by storage_task before it sets EV_STORAGE_READY, then only read by game_task after
// waiting on that bit; the event group gives the ordering, so this is not a shared mutable variable.
static uint16_t s_cached_hiscore;

void storage_nvs_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // §4.1: the partition is full or was written by a newer NVS format; it can't be used as is.
        ESP_LOGW(TAG, "nvs init: %s, erasing partition", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

uint16_t storage_get_cached_hiscore(void)
{
    return s_cached_hiscore;
}

// Opens the namespace and loads the highscore (default 0). Returns false if NVS can't be used.
static bool storage_init(nvs_handle_t *h)
{
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open: %s", esp_err_to_name(err));
        return false;
    }
    uint16_t hi = 0;
    err = nvs_get_u16(*h, NVS_KEY_HISCORE, &hi);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {   // NOT_FOUND = first boot, keep 0
        ESP_LOGE(TAG, "nvs_get_u16: %s", esp_err_to_name(err));
        hi = 0;
    }
    s_cached_hiscore = hi;
    ESP_LOGI(TAG, "loaded hi=%u", (unsigned)hi);
    return true;
}

static void storage_save(nvs_handle_t h, uint16_t hi)
{
    esp_err_t err = nvs_set_u16(h, NVS_KEY_HISCORE, hi);
    if (err == ESP_OK) {
        err = nvs_commit(h);   // the slow part (flash write); that's why it lives in this task
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "saved hi=%u", (unsigned)hi);
    } else {
        ESP_LOGE(TAG, "save hi=%u: %s", (unsigned)hi, esp_err_to_name(err));
    }
}

static void storage_task(void *arg)
{
    (void)arg;
    nvs_handle_t h = 0;
    const bool ok = storage_init(&h);
    // RTOS[event-group]: READY even if NVS failed; the game still runs, just without persistence
    xEventGroupSetBits(sys_events, EV_STORAGE_READY);

    for (;;) {
        storage_req_t req;
        // RTOS[queue]: sleep until game_task reports a new record; lowest priority, so it never delays play
        xQueueReceive(storage_queue, &req, portMAX_DELAY);
        if (ok) {
            storage_save(h, req.hiscore);
        } else {
            ESP_LOGE(TAG, "nvs unavailable, hi=%u not saved", (unsigned)req.hiscore);
        }
    }
}

void storage_task_start(void)
{
    // RTOS[task]: prio 1, the least urgent work in the system; flash writes may take milliseconds
    BaseType_t ok = xTaskCreatePinnedToCore(storage_task, "storage_task", STORAGE_TASK_STACK, NULL,
                                            STORAGE_TASK_PRIO, NULL, APP_CORE);
    configASSERT(ok == pdPASS);
}
