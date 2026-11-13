#pragma once
// game_task: owns the §6.1 state machine; every GAME_TICK_MS it glues input -> game -> render (Architecture.md §4.4).

// Create the task (prio GAME_TASK_PRIO, pinned to APP_CORE).
void game_task_start(void);
