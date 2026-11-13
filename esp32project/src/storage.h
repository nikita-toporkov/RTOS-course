#pragma once
// storage_task: persists the highscore in NVS (Architecture.md §4.6).

#include <stdint.h>

// nvs_flash_init() with the §4.1 erase-and-retry recovery. Call once from app_main before any task starts.
void storage_nvs_init(void);

// Create storage_task (prio STORAGE_TASK_PRIO, pinned to APP_CORE). It loads the highscore,
// sets EV_STORAGE_READY, then serves storage_queue.
void storage_task_start(void);

// Highscore loaded at init. Valid only after EV_STORAGE_READY; game_task reads it once.
uint16_t storage_get_cached_hiscore(void);
