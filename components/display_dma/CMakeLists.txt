idf_component_register(
    SRCS
        "display_dma.c"
        "display_staging.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_lcd
        esp_lvgl_adapter
        heap
        log
)
