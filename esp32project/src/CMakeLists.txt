idf_component_register(
    SRCS
        "main.c"
        "app_ipc.c"
        "bsp_i2c.c"
        "gfx.c"
        "ssd1306.c"
        "display_task.c"
        "mpu6050.c"
        "imu_task.c"
        "buttons.c" "game.c" "render.c" "game_task.c" "storage.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_i2c esp_driver_gpio esp_timer nvs_flash
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
