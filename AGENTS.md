# AGENTS.md — rules for coding agents (TiltPong)

**What** to build is in `Architecture.md`, the source of truth.
**How** to work is in this file. Read both fully before your first change.
Tool-specific files (`CLAUDE.md`, `.cursorrules`, …) should only point here.

---

## 1. Session start checklist
1. Read `Architecture.md` and `STATUS.md` (create `STATUS.md` from §8 if it doesn't exist).
2. Pick the **next open milestone** from `STATUS.md`, or the one the human assigned.
3. Run `pio run -e esp32s3` and `pio test -e native` to confirm the baseline is green before touching anything. If it isn't, fix the baseline first or report it.
4. Run `pio device list` to see whether a board is attached (§4).

---

## 2. Commands (all non-interactive)

| Purpose | Command |
|---|---|
| Build firmware | `pio run -e esp32s3` |
| Flash | `pio run -e esp32s3 -t upload` (add `--upload-port <port>` if several ports) |
| Host unit tests | `pio test -e native` |
| Capture serial log | `~/.platformio/penv/bin/python tools/serial_capture.py --reset --seconds 15` |
| List boards | `pio device list` |
| Clean | `pio run -e esp32s3 -t clean` |
| Re-apply `sdkconfig.defaults` | `rm -rf .pio sdkconfig.esp32s3 && pio run -e esp32s3` |

**Forbidden (they block a non-interactive shell):** `pio device monitor`, `-t monitor`, `-t menuconfig`, `idf.py monitor`. Use `serial_capture.py` instead.

`sdkconfig.defaults` is applied **only** when no generated `sdkconfig.esp32s3` exists. After editing it, use the re-apply command above.

### `tools/serial_capture.py` (create it in M0, about 50 lines, pyserial only)
- `--port` (default: auto-detect via `serial.tools.list_ports`; prefer VID 0x10C4 (CP210x) or 0x1A86 (WCH), i.e. the **UART** USB-C port, not the native USB port), `--baud 115200`, `--seconds N`, `--out logs/serial.log`, `--reset`.
- Open with `dtr=False, rts=False` set **before** `open()` so the board isn't held in reset or bootloader.
- `--reset` pulses EN: `rts=True`, sleep 100 ms, `rts=False`. This captures the boot log from the start.
- Writes to stdout and to `--out`. Exit code 0 even on timeout.

### Decoding a crash ("Guru Meditation" / backtrace)
```
ADDR2LINE=$(find ~/.platformio/packages -name '*esp32s3-elf-addr2line' | head -1)
$ADDR2LINE -pfiaC -e .pio/build/esp32s3/firmware.elf <addr1> <addr2> ...
```

---

## 3. Definition of done (every change)
- [ ] `pio run -e esp32s3`: success, **zero warnings in `src/`**. `src/CMakeLists.txt` sets `target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)`. Use `(void)arg;` for unused task parameters.
- [ ] `pio test -e native`: all tests pass. Logic changes in `game.c` come with tests.
- [ ] Hardware check done (§4) or explicitly marked `HW-UNVERIFIED`.
- [ ] `STATUS.md` updated.
- [ ] Commit (if git is set up): `M<n>: <short summary>`, one milestone per commit, only when green.

---

## 4. Hardware verification
Agents can see **serial logs**. They **cannot** see the OLED or move the sensor.

**Board attached** (`pio device list` shows a CP210x/WCH port): flash, run `serial_capture.py --reset`, and grep for the log contract lines (§5) the milestone requires.

**Visual or physical checks** (anything on the OLED, tilt feel, button presses): stop and send the human a block in exactly this form, then wait.
```
HW CHECK — M<n>
Setup:    <what to connect / flash>
Do:       1. ... 2. ...
Expect:   - <observable result>
Reply:    PASS, or FAIL + what you saw (photo of OLED welcome)
```
Record the answer in `STATUS.md`.

**No board attached:** finish the code, mark the milestone `HW-UNVERIFIED`, and include the HW CHECK block in your report.

---

## 5. Logging contract
These lines are how agents verify behaviour. Keep them exactly (tag = file module name, `ESP_LOGI` unless noted).

| Tag | Line | When |
|---|---|---|
| `main` | `TiltPong <APP_VERSION> boot` | first line of `app_main` |
| `i2c` | `found 0x%02X` | per device in the bus scan |
| `display` | `ready` | after SSD1306 init |
| `imu` | `ready whoami=0x%02X` / `ESP_LOGE: not found` | after init |
| `imu` | `angle=%.1f` | **only** if `APP_DEBUG_IMU`, max 5 per second |
| `btn` | `press A` / `press B` | each accepted press |
| `game` | `state %s -> %s` | every state change |
| `game` | `over score=%u hi=%u new=%d` | entering GAME_OVER |
| `storage` | `loaded hi=%u` / `saved hi=%u` | at init / after commit |
| `stats` | `%s hwm=%u` | only if `APP_DEBUG_STATS` |

No logging in ISRs, and nothing in a per-tick path except the rate-limited debug lines.

---

## 6. Code conventions
- **C11, ESP-IDF APIs only.** No Arduino and no third-party components. Write the SSD1306, MPU-6050 and gfx drivers yourself; that is part of the lesson.
- Files and functions: `snake_case`, prefixed by module (`ssd1306_flush()`, `gfx_text()`). File-private symbols are `static`. Headers use `#pragma once`.
- **No magic numbers:** pins, addresses, timings and game tuning go in `app_config.h`. RTOS handles and message types go in `app_ipc.h`.
- **RTOS comment tag:** every FreeRTOS call gets a one-line comment `// RTOS[<concept>]: <why>`, e.g. `// RTOS[mailbox]: overwrite, reader only needs the newest sample`. Concept names: `task`, `delay-until`, `queue`, `mailbox`, `buffer-pool`, `mutex`, `event-group`, `notify`, `isr`, `timer`. `grep -rn "RTOS\[" src` must give a readable tour.
- Register writes cite their source: `// MPU-6050 RM §4.x` or `// SSD1306 DS §10.x`. Never guess a register value. If a datasheet is unavailable, say so in the report.
- `game.c` and `render.c` include no FreeRTOS, ESP-IDF or driver headers. Randomness comes from an internal xorshift seeded by `game_reset()`, never `rand()` or `esp_random()`, so tests are deterministic.
- New source files go into the **explicit** `SRCS` list in `src/CMakeLists.txt`. If an IDF header isn't found, add the component to `PRIV_REQUIRES` (e.g. `esp_driver_i2c`, `esp_driver_gpio`, `nvs_flash`).
- Keep functions under about 50 lines. Comment the *why*, not the *what*.

---

## 7. Boundaries

**Never, without written approval from the human:**
- Edit `Architecture.md`. Propose changes under *Spec questions* in `STATUS.md` instead.
- Change pins, I2C addresses, task priorities, the set of RTOS objects, or the state machine.
- Enable PSRAM, Wi-Fi or BLE, or add libraries or components.
- Use `malloc`/`free` after init, `vTaskDelay` for periodic loops (use `vTaskDelayUntil`), or busy-wait loops.
- Call blocking or I2C/log functions from an ISR, or hold `i2c_mutex` while waiting on anything else.
- Use shared global variables between tasks. Use the objects in `app_ipc.h`.
- Erase NVS or flash, or delete files you didn't create.

**Allowed, but record it in `STATUS.md`:**
- Increase a task stack (state the measured high-water mark).
- Tune game constants in `app_config.h` after human playtesting.
- Change `IMU_TILT_AXIS` / `IMU_TILT_INVERT` after the M2 hardware check.

**When stuck:** after 3 failed attempts at the same problem, stop. Report what you tried, the exact error or log, and your best hypothesis. Don't paper over a failure (e.g. by disabling a check, raising timeouts blindly, or deleting a test).

---

## 8. Coordination & `STATUS.md`
Milestones are sequential (M0 → M7). **Exception:** M4 (pure `game.c` + tests) has no hardware dependency and may run in parallel with M1–M3.

Each milestone has its own files (see `Architecture.md` §3). Shared files (`app_config.h`, `app_ipc.h`, `main.c`, `src/CMakeLists.txt`) are changed **additively**: add your entries and don't reorder or rewrite others'.

`STATUS.md` template:
```markdown
# STATUS
| M | Title | State | HW | Notes |
|---|-------|-------|----|-------|
| M0 | Skeleton + I2C scan | todo / doing / done | PASS / FAIL / UNVERIFIED | |
...
## Deviations      (what, why, milestone)
## Spec questions  (open items for the Architect)
## HW check log    (date, milestone, result, observations)
```

---

## 9. Report format (end of every task)
```
Milestone: M<n> — <title>      State: done | blocked
Changed:   <files>
Build:     OK (0 warnings) | FAIL <excerpt>
Tests:     <n>/<n> pass
HW:        PASS | UNVERIFIED (+ HW CHECK block) | FAIL <log excerpt>
Deviations / Spec questions: <none | list>
Next:      <next milestone or what you need from the human>
```

---

## 10. Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| Upload: "Failed to connect" | Hold **BOOT**, tap **RST**, retry upload. Check you're on the **UART** USB-C port. |
| `Permission denied /dev/ttyUSB0` | Human must add the user to `dialout` (Linux) and re-login. Don't `chmod` devices. |
| No serial output | Wrong port (native USB vs UART), or capture was opened with DTR/RTS asserted. |
| I2C scan finds nothing | Swapped SDA/SCL, missing GND, or no pull-ups. Check bus init uses GPIO 8/9. |
| OLED at 0x3D, not 0x3C | Set `OLED_ADDR` in `app_config.h` and note it as a deviation. |
| `ESP_ERR_TIMEOUT` on I2C | Bus held by a crashed transaction or missing pull-ups. Re-init the bus and check the mutex is released on every path. |
| `WHO_AM_I` ≠ 0x68 | Clone chip: log a warning and continue (per spec). Only NACK means not found. |
| Task watchdog triggered | A task loop doesn't block. Find the loop without an RTOS wait. |
| Stack overflow / canary | Raise that task's stack, measure the high-water mark (`APP_DEBUG_STATS`), record it in `STATUS.md`. |
| Native test link error `sinf` | `-lm` missing from `[env:native] build_flags`. |
| `sdkconfig.defaults` change ignored | Delete `sdkconfig.esp32s3` and `.pio`, then rebuild. |
