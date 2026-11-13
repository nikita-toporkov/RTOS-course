# STATUS
| M | Title | State | HW | Notes |
|---|-------|-------|----|-------|
| M0 | Skeleton + I2C scan | done | PASS | Builds with 0 warnings. Boots on COM11. Scan finds 0x3C (OLED) and 0x68 (MPU-6050). Native env reports "nothing to build" until M4 adds tests. |
| M1 | SSD1306 + gfx + display_task + buffer pool | todo | — | |
| M2 | MPU-6050 + imu_task (INT notify) | todo | — | |
| M3 | Buttons + button_task | todo | — | |
| M4 | game.c + native Unity tests | todo | — | |
| M5 | game_task state machine + render + timers | todo | — | |
| M6 | storage_task + NVS | todo | — | |
| M7 | Polish + APP_DEBUG_STATS | todo | — | |

## Deviations      (what, why, milestone)
- M0: the project root is `esp32project/`, not the repo root. Approved by the human 2026-11-13 (spec Q1). Per the human, all `.md` files (AGENTS, Architecture, README, STATUS) now also live in `esp32project/`, so the layout matches Architecture §3.
- M0: `sdkconfig.defaults` has an extra line, `CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y`. Approved by the human 2026-11-13 (spec Q2).
- M0: `platform = espressif32@7.0.1` is kept pinned (pre-existing).

## Spec questions  (open items for the Architect)
1. ~~**(M0) Project root location.** Architecture §3 puts `platformio.ini`, `CMakeLists.txt`, `src/`, `tools/` at the repo root, but the existing PlatformIO project lives in `esp32project/` (env `rymcu-esp32-s3-devkitc-1`, pinned `espressif32@7.0.1`). Proposal: treat `esp32project/` as the project root and keep the doc files at the repo root. The env would be renamed to `esp32s3` and the platform pin kept.~~ **Approved 2026-11-13.**
2. ~~**(M0) Flash size.** README says flash size must be set to 8 MB via menuconfig. That setting lives in `sdkconfig.rymcu-esp32-s3-devkitc-1`. After the rename, a fresh `sdkconfig.esp32s3` would default to 2 MB. Proposal: add `CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y` to `sdkconfig.defaults` (beyond the 4 lines listed in §3). The old sdkconfig file is left untouched because I didn't create it.~~ **Approved 2026-11-13.**

## HW check log    (date, milestone, result, observations)
- 2026-11-13, M0, FAIL: flashed via COM11 (CP210x). Boot log is OK (`TiltPong 0.1.0 boot`, 8 MB flash detected), but the scan of 0x08–0x77 found no devices. Expected 0x3C and 0x68.
- 2026-11-13, M0, FAIL (partial): wiring done. Two captures both show only `found 0x3C` (OLED). No reply at 0x68 or 0x69 (MPU-6050). Asked the human to check the MPU wiring.
- 2026-11-13, M0, PASS: the human fixed the MPU wiring. Their log shows `i2c: found 0x3C` and `i2c: found 0x68`, then `main_task: Returned from app_main`. Captured by the human because COM11 was held by their monitor.
