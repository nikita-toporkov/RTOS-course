#pragma once
// display_task: owns the SSD1306 and returns flushed buffers to the pool (Architecture.md §4.5).

// Create the task (prio DISPLAY_TASK_PRIO, pinned to APP_CORE). Sets EV_DISPLAY_READY when the panel is up.
void display_task_start(void);
