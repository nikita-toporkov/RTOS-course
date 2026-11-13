#pragma once
// Two soft keys: GPIO ISR -> btn_isr_queue -> button_task (debounce) -> ui_event_queue (Architecture.md §4.3).

// Configure GPIOs + ISRs and create button_task (prio BUTTON_TASK_PRIO, pinned to APP_CORE).
// Requires gpio_install_isr_service() to have been called (app_main does it).
void buttons_start(void);
