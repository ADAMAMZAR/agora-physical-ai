idf_component_register(
    SRCS "trigger_engine.c" "beep.c" "ultrasonic_filter.c" "ultrasonic.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_mcpwm esp_driver_gpio esp_rom
)
