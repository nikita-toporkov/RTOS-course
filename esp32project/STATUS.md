# STATUS
| M | Title | State | HW | Notes |
|---|-------|-------|----|-------|
| M0 | Skeleton + I2C scan | done | PASS | Builds with 0 warnings. Boots on COM11. Scan finds 0x3C (OLED) and 0x68 (MPU-6050). Native env reports "nothing to build" until M4 adds tests. |
| M1 | SSD1306 + gfx + display_task + buffer pool | done | PASS | Builds with 0 warnings. 100 frames, 0 dropped, no I2C errors. Human confirmed the OLED shows the border, text and animation. |
| M2 | MPU-6050 + imu_task (INT notify) | done | PASS | Builds with 0 warnings. INT is not wired, so `CONFIG_IMU_USE_INT=0` polls with vTaskDelayUntil at 100 Hz (log: `rate=100 Hz`). The still angle is steady at about 59.5°, which the M5 neutral capture handles. Human confirmed the bar follows the tilt. Axis X, no invert. |
| M3 | Buttons + button_task | done | PASS | Builds with 0 warnings and boots with no stray presses. The log shows independent `press A` / `press B` events, never simultaneous; the closest accepted presses are 264 ms apart, so there are no bounce duplicates. The OLED count matched the log. |
| M4 | game.c + native Unity tests | done | n/a | `pio test -e native`: 17/17 pass, covering wall bounces, paddle hit (score, speed, angle, no double hit), miss, speed cap, paddle clamp and smoothing, plus a 20 000-tick auto-play invariant. `game.c` is in the firmware SRCS and builds with 0 warnings; nothing calls it until M5. No hardware check, because the logic is host-tested. |
| M5 | game_task state machine + render + timers | done | PASS | Builds with 0 warnings, 17/17 tests pass, and render.c compiles on the host (pure). A 3-minute play log shows every §6.1 transition with READY taking exactly 1500 ms, and `new=1` only on a real record. The human confirmed all screens, the blink, the input lock and the tilt feel. Button GPIOs are swapped to match the wiring (see Deviations). |
| M6 | storage_task + NVS | done | PASS | Builds with 0 warnings, 17/17 tests pass. First boot gave `loaded hi=0`. After the human set a record and power-cycled the board, the log shows `rst:0x1 (POWERON)` … `storage: loaded hi=15` and the menu showed it. Writes happen only on a new record: game_task sends a `storage_req_t` only when `new_record`, and the M5 log shows `new=0` for non-records. |
| M7 | Polish + APP_DEBUG_STATS | todo | — | |

## Deviations      (what, why, milestone)
- M0: the project root is `esp32project/`, not the repo root. Approved by the human 2026-11-13 (spec Q1). Per the human, all `.md` files (AGENTS, Architecture, README, STATUS) now also live in `esp32project/`, so the layout matches Architecture §3.
- M0: `sdkconfig.defaults` has an extra line, `CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y`. Approved by the human 2026-11-13 (spec Q2).
- M0: `platform = espressif32@7.0.1` is kept pinned (pre-existing).

- M1: `app_main` runs a 5 s animated test pattern (`APP_DISPLAY_TEST_PATTERN`) as a stand-in frame producer until game_task exists (M5). It is bring-up only and is removed or disabled in M5.
- M1: `gfx_vline()` and `gfx_text_width()` were added beyond the §3 list (needed for the right wall and text centring).
- M1: SSD1306 register citations were written from memory because the datasheet PDF was not available offline.

- M2: `gpio_install_isr_service(0)` is called once in `app_main`, not in button_task (§4.3), because both the IMU INT pin and the buttons need it and a second install fails.
- M2: **INT not wired** (human, 2026-11-13: the MPU module uses only VCC/GND/SDA/SCL). `CONFIG_IMU_USE_INT=0`, so imu_task uses the §4.2 `vTaskDelayUntil(10 ms)` fallback. The notify/ISR path is still in the code but compiled out. The `notify` and `isr` concepts get taught by the buttons in M3 instead.
- M2: the test pattern runs until reset (`TEST_PATTERN_FRAMES=0`). Before this change it stopped after 1200 frames, which the human reported as a freeze.
- M2: `APP_DEBUG_IMU=1` for verification. Besides `angle=%.1f` (max 5/s) it logs `rate=%u Hz` once per second. Switch it off in M7.
- M2: the test pattern in `app_main` now shows the live angle and a tilt bar, and runs 60 s.

- M3: the test pattern drains `ui_event_queue` and shows `BTN A:n B:n`, standing in for game_task until M5.

- M4: interpretations of §6.3 where the spec is silent:
  - The ball position is its top-left corner, and the ball stays fully inside y 9..63 and left of the wall line at x=127.
  - A hit is detected when the ball's left edge crosses the paddle face (x=4) while moving left and overlaps the paddle vertically.
  - The hit offset is normalised by (PADDLE_H+BALL_SIZE)/2.
  - Walls reflect the overshoot.
  - After a miss, `game_step()` is a no-op until `game_reset()`.
  - Seed 0 is replaced with a fixed non-zero seed (xorshift requirement).
- M4: `game_paddle_y_max()` was added to the API, beyond the 3 §6.3 functions, for render and tests. `game_t` fields are public.

- M5: the bring-up test pattern and its `APP_DISPLAY_TEST_PATTERN` / `TEST_PATTERN_*` constants are removed from `main.c` and `app_config.h`. game_task is now the only frame producer.
- M5: until M6, `EV_STORAGE_READY` is never set. game_task waits the 2 s timeout, logs `W game: storage not ready, hiscore=0` and continues with hiscore 0 (it isn't persisted).
- M5: the blink and input-lock timer callbacks live in `app_ipc.c` next to the `xTimerCreate` calls, because every RTOS object is created in `app_ipc_init()`.
- M5: in READY the paddle sits still at the centre while the neutral angle is captured (the mean of the last 10 samples of the 1.5 s countdown). The countdown shows 3, 2, 1 for 0.5 s each. The serve seed is `esp_timer_get_time()` when READY is entered.
- M6: NVS init (§4.1 step 1, erase and retry only on NO_FREE_PAGES or NEW_VERSION_FOUND) is `storage_nvs_init()` in storage.c, called first in app_main. If storage_task fails to open NVS it still sets EV_STORAGE_READY with hi=0 and logs an error for each save, so the game runs without persistence.
- M5: an IMU-ready wait that times out (neither READY nor ERROR within 2 s) is treated as an IMU error and goes to the ERROR screen.
- M5: **pin change, requested by the human 2026-11-13** ("I wired them the other way"). `BTN_A_GPIO=5` and `BTN_B_GPIO=4`, swapped from Architecture §2 (A=4, B=5). Architecture.md is not edited; proposed under Spec questions.

## Spec questions  (open items for the Architect)
3. **(M5) Button pins.** The physical wiring has BTN_A on GPIO 5 and BTN_B on GPIO 4, the reverse of §2. Proposal: update the §2 pin table to A=5, B=4 (already applied in `app_config.h` at the human's request).
1. ~~**(M0) Project root location.** Architecture §3 puts `platformio.ini`, `CMakeLists.txt`, `src/`, `tools/` at the repo root, but the existing PlatformIO project lives in `esp32project/` (env `rymcu-esp32-s3-devkitc-1`, pinned `espressif32@7.0.1`). Proposal: treat `esp32project/` as the project root and keep the doc files at the repo root. The env would be renamed to `esp32s3` and the platform pin kept.~~ **Approved 2026-11-13.**
2. ~~**(M0) Flash size.** README says flash size must be set to 8 MB via menuconfig. That setting lives in `sdkconfig.rymcu-esp32-s3-devkitc-1`. After the rename, a fresh `sdkconfig.esp32s3` would default to 2 MB. Proposal: add `CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y` to `sdkconfig.defaults` (beyond the 4 lines listed in §3). The old sdkconfig file is left untouched because I didn't create it.~~ **Approved 2026-11-13.**

## HW check log    (date, milestone, result, observations)
- 2026-11-13, M0, FAIL: flashed via COM11 (CP210x). Boot log is OK (`TiltPong 0.1.0 boot`, 8 MB flash detected), but the scan of 0x08–0x77 found no devices. Expected 0x3C and 0x68.
- 2026-11-13, M0, FAIL (partial): wiring done. Two captures both show only `found 0x3C` (OLED). No reply at 0x68 or 0x69 (MPU-6050). Asked the human to check the MPU wiring.
- 2026-11-13, M0, PASS: the human fixed the MPU wiring. Their log shows `i2c: found 0x3C` and `i2c: found 0x68`, then `main_task: Returned from app_main`. Captured by the human because COM11 was held by their monitor.
- 2026-11-13, M1, log PASS: `display: ready`, then 100 frames with 0 dropped and no I2C errors. Visual check pending.
- 2026-11-13, M1, PASS: human confirmed the visual check (border, PONG title, text, frame counter, sliding bar).
- 2026-11-13, M2, partial: whoami=0x68 and readings work, but `rate=20 Hz` with `no data-ready interrupt` means INT on GPIO 6 never fires. The resting angle drifts from 67° to 73°.
- 2026-11-13, M2, PASS: after switching to polling, `rate=100 Hz` and the still angle holds at 59.5° without drift. Tilting gives smooth swings of about ±50°. Human confirmed the OLED bar follows the tilt. IMU_TILT_AXIS=X and IMU_TILT_INVERT=0 are unchanged.
- 2026-11-13, M3, PASS: rapid presses on both buttons. The OLED showed `BTN A:19 B:19` and matched the log, which has 1 line per accepted press, A and B never together, and a minimum gap of 264 ms (above the 200 ms lockout). The human confirmed the buttons are independent and accepted M3. The exact-count recount (3×A, 2×B, B held) was offered but not done.
- 2026-11-13, M5, PASS: log `logs/m5_play.log` shows splash → menu → ready → play → game over, plus AGAIN and EXIT. READY lasts 1500 ms. Records: `score=2 hi=2 new=1`, then `score=0 hi=2 new=0`, then `score=4 hi=4 new=1`. No errors or resets in 3 minutes. The human said "everything is fine" and asked to swap A/B because of the physical wiring. The swap was reflashed but not re-checked yet.
- 2026-11-13, M6, PASS: the human set a record, scored 0 on the next round, unplugged USB and replugged it. Their menu showed the record. The boot log after power-on shows `storage: loaded hi=15`. The idle check (10 s, `logs/m6_idle.log`) had 0 stray presses, so the extra presses in `logs/m6_boot.log` were the human using the board during the flash.
