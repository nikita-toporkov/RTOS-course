idf_component_register(
    SRCS
        "main.c"
        "app_ipc.c"
        "bsp_i2c.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_i2c
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
