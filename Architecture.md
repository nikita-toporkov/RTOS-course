# Architecture.md — TiltPong (ESP32-S3 + FreeRTOS)

> **Source of truth for all coding agents.** If code and this file disagree, this file wins; change it here first.
> Goal: a working, single-player Pong on a 128×64 OLED. The paddle is controlled by tilting the MPU-6050, and the menus use two buttons.
> Purpose: education. The structure deliberately exercises the core FreeRTOS primitives (§5). Keep code small, readable and commented where an RTOS concept is used.

---

## 1. Decisions (fixed)

| Topic | Decision |
|---|---|
| Framework | **ESP-IDF (C, C11)** via PlatformIO, `framework = espidf` |
| Game mode | **Solo wall / survival**: ball bounces off top, bottom and right walls; player paddle on the left. Score = number of successful returns. First miss = game over. |
| Highscore | Best score, `uint16_t`, persisted in **NVS** |
| Control | **Absolute**: tilt angle → paddle Y position |
| Display | DFRobot **DFR0650** Fermion 0.96" 128×64, **SSD1306**, used in **I2C** mode (default), addr **0x3C** |
| IMU | MPU-6050, I2C addr **0x68** (AD0 → GND) |
| RTOS scope | Tasks, priorities, `vTaskDelayUntil`, queues (FIFO, mailbox, buffer pool), mutex, event group, direct-to-task notification, ISR→task, software timers (auto-reload + one-shot) |
| Cores | ESP-IDF runs SMP. All app tasks are pinned to **core 1** (`xTaskCreatePinnedToCore(..., 1)`) for predictable behaviour. Multicore is out of scope. |
| PSRAM | Not used (leave disabled). |

---

## 2. Hardware & pin map

Board: ESP32-S3-DevKitC-1 v1.1, module N8R8 (8 MB flash, 8 MB **octal** PSRAM).

**Never use:** GPIO 0, 3, 45, 46 (strapping); 19, 20 (USB); 26–32 (flash); **33–37 (octal PSRAM)**; 43, 44 (UART0 console); 38 (on-board RGB LED, v1.1).

| Signal | GPIO | Notes |
|---|---|---|
| I2C SDA | **8** | Shared bus: OLED + MPU-6050 |
| I2C SCL | **9** | 400 kHz. Enable internal pull-ups too (modules normally have their own). |
| MPU-6050 INT | **6** | Data-ready interrupt, rising edge. Optional: see `CONFIG_IMU_USE_INT` (§4.2). |
| BTN_A (left soft key) | **4** | Button to GND, internal pull-up, **active LOW** |
| BTN_B (right soft key) | **5** | Button to GND, internal pull-up, **active LOW** |

Wiring:
- OLED DFR0650: VCC→3V3, GND→GND, SCL→9, SDA→8. **Leave D/C and CS unconnected.** That keeps I2C mode at 0x3C. If the I2C scan at bring-up shows 0x3D instead, set `OLED_ADDR` to that.
- MPU-6050 (e.g. GY-521): VCC→3V3, GND→GND, SCL→9, SDA→8, AD0→GND, INT→6.
- Buttons: one leg to the GPIO, the other to GND. An optional 100 nF capacitor to GND helps with bounce.

---

## 3. Project layout

```
AGENTS.md               # how agents work (commands, rules, verification)
STATUS.md               # milestone progress, deviations, spec questions
platformio.ini
sdkconfig.defaults
CMakeLists.txt          # IDF project file: include($ENV{IDF_PATH}/tools/cmake/project.cmake); project(tiltpong)
.gitignore              # .pio/  sdkconfig.esp32s3  logs/
tools/
  serial_capture.py     # non-interactive serial log capture (see AGENTS.md §2)
src/
  CMakeLists.txt        # idf_component_register(SRCS <explicit list> INCLUDE_DIRS ".")
                        # + target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
  main.c                # app_main: create RTOS objects, init drivers, create tasks
  app_config.h          # ALL pins, addresses, timing & game constants (no magic numbers elsewhere)
  app_ipc.h/.c          # RTOS object handles + message types (single place)
  bsp_i2c.h/.c          # I2C bus init, device handles, bus mutex
  ssd1306.h/.c          # SSD1306 init + page flush
  gfx.h/.c              # 1-bpp framebuffer: clear, pixel, hline, fill_rect, text, bitmap
  font5x7.h             # ASCII 0x20–0x7E, 5×7 + 1 px spacing
  mpu6050.h/.c          # register driver: init, who_am_i, read_raw
  buttons.h/.c          # GPIO ISR + button_task (debounce)
  imu_task.h/.c         # sampling + complementary filter → mailbox
  game.h/.c             # PURE game logic (no FreeRTOS/ESP-IDF includes) → host-testable
  render.h/.c           # draws each screen into a framebuffer (pure, uses gfx)
  game_task.h/.c        # state machine, fixed tick, glues input → game → render
  display_task.h/.c     # owns SSD1306, flushes frames
  storage.h/.c          # NVS + storage_task
test/
  test_game/test_game.c # Unity tests for game.c (native env)
```

`platformio.ini` (minimum):
```ini
[env:esp32s3]
platform = espressif32
board = esp32-s3-devkitc-1
framework = espidf
monitor_speed = 115200
monitor_filters = esp32_exception_decoder
test_ignore = *            ; on-target: no unit tests

[env:native]
platform = native
test_build_src = yes       ; compile src/ for tests, filtered to game.c below
build_flags = -std=c11 -Isrc -lm
build_src_filter = -<*> +<game.c>
```

`sdkconfig.defaults`:
```
CONFIG_FREERTOS_HZ=1000
CONFIG_FREERTOS_USE_TRACE_FACILITY=y
CONFIG_FREERTOS_USE_STATS_FORMATTING_FUNCTIONS=y
CONFIG_ESP_TASK_WDT_EN=y
```

**I2C driver API:** use the new `driver/i2c_master.h` (ESP-IDF ≥ 5.2). Agents must check the installed framework version first (the build log prints it). If it is older than 5.2, use the legacy `driver/i2c.h` and note that in a comment at the top of `bsp_i2c.c`. Do not mix the two APIs.

---

## 4. Tasks

| Task | Prio | Stack | Period / trigger | Owns | Produces |
|---|---|---|---|---|---|
| `imu_task` | 6 | 3072 | Notification from MPU INT ISR (100 Hz) | MPU-6050 | `imu_mailbox` |
| `button_task` | 5 | 2048 | `btn_isr_queue` (from GPIO ISR) | GPIO 4/5 | `ui_event_queue` |
| `game_task` | 4 | 4096 | `vTaskDelayUntil`, **20 ms (50 Hz)** | game state, highscore cache | frames, `storage_queue` |
| `display_task` | 3 | 3072 | `frame_ready_queue` | SSD1306, framebuffers | returns buffers to `frame_free_queue` |
| `storage_task` | 1 | 3072 | `storage_queue` | NVS handle | — |
| Timer service (IDF) | default | default | software timers | — | event-group bits |

Rules: priority = urgency (short, time-critical work highest). Every task loop blocks on an RTOS object; no busy-waiting. Never call `vTaskDelay(0)` as a yield.

### 4.1 Startup sequence (`app_main`)
1. `nvs_flash_init()` (erase and retry on `ESP_ERR_NVS_NO_FREE_PAGES` / `NEW_VERSION_FOUND`).
2. Create every RTOS object in `app_ipc_init()`. Each create is checked with `configASSERT`.
3. `bsp_i2c_init()`. Log an **I2C scan** of 0x08–0x77 (bring-up aid; keep it, it's cheap).
4. Create the tasks. Each task runs its own driver init, then sets its READY bit in `sys_events`.
5. `game_task` waits with `xEventGroupWaitBits(EV_DISPLAY_READY | EV_STORAGE_READY, timeout 2 s)`, then waits for `EV_IMU_READY` **or** `EV_IMU_ERROR`. On IMU error it shows the `ERROR` screen ("IMU NOT FOUND").
6. `app_main` returns (its task is deleted by IDF).

### 4.2 `imu_task`
- Init MPU-6050:
  - `PWR_MGMT_1 (0x6B) = 0x01` (wake, PLL on gyro X)
  - `CONFIG (0x1A) = 0x03` (DLPF ~44 Hz)
  - `SMPLRT_DIV (0x19) = 9` (1 kHz/10 = 100 Hz)
  - `GYRO_CONFIG (0x1B) = 0x00` (±250 °/s, 131 LSB/°/s)
  - `ACCEL_CONFIG (0x1C) = 0x00` (±2 g, 16384 LSB/g)
  - `INT_PIN_CFG (0x37) = 0x00` (active high, push-pull, 50 µs pulse)
  - `INT_ENABLE (0x38) = 0x01` (DATA_RDY)
- Check `WHO_AM_I (0x75)`. 0x68 is expected. Any other non-zero value (clones report others) → log a warning and continue. A NACK means set `EV_IMU_ERROR`.
- Loop: `ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50))`. On timeout, log and continue. Then burst-read 14 bytes from `ACCEL_XOUT_H (0x3B)` while holding the I2C mutex.
- `CONFIG_IMU_USE_INT = 0` fallback (INT not wired): replace the notification wait with `vTaskDelayUntil(10 ms)`.
- Angle: a complementary filter, `angle = 0.98*(angle + gyro_rate*dt) + 0.02*accel_angle`, where `accel_angle = atan2f(a_axis, a_z)` in degrees. Which axis is used and its sign are set by `IMU_TILT_AXIS` and `IMU_TILT_INVERT` in `app_config.h` (they depend on how the sensor is mounted).
- Output: `xQueueOverwrite(imu_mailbox, &sample)`. The mailbox always holds the latest value.

### 4.3 `button_task`
- GPIO config: input, pull-up, `GPIO_INTR_NEGEDGE`, `gpio_install_isr_service(0)`.
- ISR (`IRAM_ATTR`): `xQueueSendFromISR(btn_isr_queue, &btn_id, &woken)`, then `portYIELD_FROM_ISR(woken)`. **Nothing else.**
- Task: receive → `vTaskDelay(20 ms)` → re-read the level. If still LOW and more than `BTN_LOCKOUT_MS = 200` has passed since the last accepted press of that button, send `{BTN_A|BTN_B}` to `ui_event_queue`. Otherwise drop it.

### 4.4 `game_task` (owner of the state machine)
Every 20 ms tick:
1. Drain `ui_event_queue` (non-blocking).
2. `xQueuePeek(imu_mailbox, &s, 0)` to get the latest angle.
3. `game_step()` / state update (§6).
4. Render: `xQueueReceive(frame_free_queue, &idx, 0)`. If a buffer is free, `render_*(fb[idx], …)` then `xQueueSend(frame_ready_queue, &idx, 0)`. If none is free, **skip rendering this tick** (frame drop; physics stays at 50 Hz).

### 4.5 `display_task`
- Init SSD1306 (sequence below), clear the screen, set `EV_DISPLAY_READY`.
- Loop: `xQueueReceive(frame_ready_queue, &idx, portMAX_DELAY)` → flush `fb[idx]` → `xQueueSend(frame_free_queue, &idx, 0)`.
- Flush: send `0x21 0 127` and `0x22 0 7` (column/page window), then **8 chunks of 128 bytes** (control byte 0x40). **Take and release the I2C mutex per chunk** (about 3 ms each) so the IMU is never blocked for a whole frame (about 25 ms).
- Init commands (control byte 0x00): `AE, D5 80, A8 3F, D3 00, 40, 8D 14, 20 00, A1, C8, DA 12, 81 CF, D9 F1, DB 40, A4, A6, AF`.
- Framebuffer format = SSD1306 native: `uint8_t fb[8][128]`, byte = 8 vertical pixels, LSB on top. Pixel (x,y) → `fb[y>>3][x] bit (y&7)`.

### 4.6 `storage_task`
- `storage_init()` (called inside the task before READY) opens namespace `"pong"` and reads key `"hiscore"` (u16, default 0) into a value that `game_task` reads once after READY via `storage_get_cached_hiscore()`.
- Loop: `xQueueReceive(storage_queue, &req, portMAX_DELAY)` → `nvs_set_u16` + `nvs_commit`. It is only ever sent when a new record is set, so flash wear is negligible.

---

## 5. RTOS objects (all declared in `app_ipc.h`)

| Object | Type | Size | Writer → Reader | Concept taught |
|---|---|---|---|---|
| `i2c_mutex` | Mutex | — | imu, display | Shared-bus protection, priority inheritance. (The IDF driver also locks internally; ours guarantees multi-transaction atomicity and is the teaching point.) |
| `btn_isr_queue` | Queue `btn_id_t` | 8 | GPIO ISR → button_task | ISR-safe API, deferred interrupt processing |
| `ui_event_queue` | Queue `btn_event_t` | 8 | button_task → game_task | FIFO messaging |
| `imu_mailbox` | Queue `imu_sample_t` | **1** | imu_task → game_task | Mailbox: `xQueueOverwrite` / `xQueuePeek` |
| `frame_free_queue` / `frame_ready_queue` | Queue `uint8_t` idx | 2 / 2 | game ↔ display | Buffer pool / double buffering without copying |
| `storage_queue` | Queue `storage_req_t` | 2 | game_task → storage_task | Offloading slow work to a low-priority task |
| `sys_events` | Event group | — | all | Startup sync, flags |
| `blink_timer` | SW timer, auto-reload, 500 ms | — | timer svc → render | Toggles `EV_BLINK` (blinking "PRESS ANY BUTTON") |
| `input_lock_timer` | SW timer, **one-shot**, 600 ms | — | timer svc → game | Sets `EV_INPUT_ENABLED` after game over so a wild press doesn't skip the result screen |
| imu_task notification | Direct-to-task notify | — | MPU INT ISR → imu_task | Lightest-weight ISR→task signal (`vTaskNotifyGiveFromISR`) |

Event bits: `EV_DISPLAY_READY`, `EV_IMU_READY`, `EV_STORAGE_READY`, `EV_IMU_ERROR`, `EV_BLINK`, `EV_INPUT_ENABLED`.

Message types:
```c
typedef enum { BTN_A = 0, BTN_B = 1 } btn_id_t;
typedef struct { btn_id_t id; } btn_event_t;
typedef struct { float angle_deg; uint32_t t_ms; } imu_sample_t;
typedef struct { uint16_t hiscore; } storage_req_t;
```
**No other shared mutable globals.** Data crosses task boundaries only through the objects above.

Debug aid (`#if APP_DEBUG_STATS`): an auto-reload 5 s timer logs `uxTaskGetStackHighWaterMark` for each task. Its callback must not block.

---

## 6. Game & UI

### 6.1 State machine (`game_task`)
```
BOOT_SPLASH --(A|B)--> MENU
MENU        --A <PLAY>--> READY --(1.5 s)--> PLAYING --(miss)--> GAME_OVER
MENU        --B <BACK>--> BOOT_SPLASH
GAME_OVER   --A <AGAIN>--> READY        (only when EV_INPUT_ENABLED)
GAME_OVER   --B <EXIT> --> BOOT_SPLASH  (only when EV_INPUT_ENABLED)
any         --EV_IMU_ERROR--> ERROR (static screen, no exit)
```
- Buttons are ignored in READY and PLAYING.
- **READY**: shows "3‥2‥1" and captures the **neutral angle** (mean of the last 10 samples). The paddle angle is measured relative to it.
- Entering GAME_OVER: if `score > hiscore`, update the cache and send a `storage_req_t`. Clear `EV_INPUT_ENABLED` and start `input_lock_timer`.

### 6.2 Screens (128×64, 5×7 font, 6 px advance)
- **BOOT_SPLASH**: large "PONG" title (2× scaled font), a ball bouncing around the screen (animated each tick), and "PRESS ANY BUTTON" blinking on `EV_BLINK`.
- **MENU**: "HIGHSCORE" + value centred. Bottom row soft keys: left `<PLAY>` (A), right `<BACK>` (B).
- **READY**: field + paddle + big countdown digit.
- **PLAYING**: HUD row y=0..7 ("SCORE n" left, "HI n" right), separator line at y=8, play field y=9..63. The right wall is drawn as a line at x=127.
- **GAME_OVER**: "GAME OVER", "SCORE n", "NEW HIGHSCORE!" if applicable, soft keys `<AGAIN>` (A) / `<EXIT>` (B). Soft keys are hidden until `EV_INPUT_ENABLED`.
- **ERROR**: message text only.

### 6.3 Gameplay (`game.c`, pure C, floats OK — the S3 has an FPU)
All constants live in `app_config.h`:

| Const | Value |
|---|---|
| Field | x 0..127, y 9..63 |
| Paddle | x = 2, w = 2, h = 14 |
| Ball | 2×2 px |
| Tilt range | ±`TILT_MAX_DEG = 25°` → paddle top..bottom, linear, clamped |
| Paddle smoothing | `y += 0.5*(target - y)` per tick |
| Serve | from mid-field toward the right wall, random angle ±30° |
| Speed | start 1.6 px/tick, ×1.06 per return, cap 4.0 px/tick |
| Paddle hit | Hit offset (−1..1 from paddle centre) → outgoing angle ±60°. Ball x is set just outside the paddle to avoid double hits. |
| Score | +1 per paddle return |
| Miss | ball x < 0 → game over |

API (keep this exact shape so it can be tested):
```c
void game_reset(game_t *g, uint32_t seed);
void game_set_paddle_target(game_t *g, float norm);   // -1..+1
game_event_t game_step(game_t *g);                    // GE_NONE | GE_HIT | GE_MISS
```

---

## 7. Coding rules
- C11, ESP-IDF style. `ESP_LOGx` with a per-file `TAG`. `ESP_ERROR_CHECK` for init-time calls only. At runtime, log errors and recover.
- No `malloc` after init. All RTOS objects are created in `app_ipc_init()` before tasks start.
- ISRs: `IRAM_ATTR`, `...FromISR` APIs only, no logging, no I2C.
- Hold `i2c_mutex` for the shortest possible time. Never hold it while waiting on another object.
- `game.c` and `render.c` must not include FreeRTOS or driver headers.
- Every RTOS call in the code carries a one-line comment naming the concept, in the format `// RTOS[mailbox]: keep only latest sample` (tag list in AGENTS.md §6). This is a teaching codebase.

---

## 8. Milestones & acceptance (do them in order; each must build and run)

| # | Deliverable | Acceptance |
|---|---|---|
| M0 | Skeleton, `platformio.ini`, `tools/serial_capture.py`, I2C init + scan | `pio run` OK. The captured log shows devices at 0x3C and 0x68. |
| M1 | `ssd1306` + `gfx` + `display_task` + buffer pool | Test pattern and text on the OLED. No I2C errors in the log. |
| M2 | `mpu6050` + `imu_task` (INT notification) | The log prints the angle at ~100 Hz (rate-limited log). Tilting gives a smooth ±angle. |
| M3 | `buttons` + `button_task` | One press = exactly one log event, no bounce duplicates. |
| M4 | `game.c` + native Unity tests | `pio test -e native` passes: wall bounce, paddle hit raises score and speed, miss gives GE_MISS, speed cap, paddle clamp. |
| M5 | `game_task` state machine + `render.c` + timers | Full flow of §6.1 works on the device, including blink and input lock. |
| M6 | `storage_task` + NVS | The highscore survives a power cycle. NVS is written only on a new record. |
| M7 | Polish + `APP_DEBUG_STATS` | Every stack high-water mark is > 512 bytes. No watchdog resets over 10 minutes of play. |

Build/flash commands: `pio run -e esp32s3`, `pio run -e esp32s3 -t upload`, `pio device monitor`, `pio test -e native`.

---

## 9. Assumptions (change here if wrong)
- The MPU-6050 is held flat in the hand, and tilting forward/back moves the paddle. Default `IMU_TILT_AXIS = X`, `IMU_TILT_INVERT = 0`. Adjust after M2.
- No sound, no Wi-Fi/BLE, no pause during play.
- The OLED is mounted in its normal orientation (`A1`/`C8` in init). For a rotated mount, use `A0`/`C0`.
