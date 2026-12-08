idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS ""
    EMBED_TXTFILES
        "../components/i18n/lang/zh.txt"
        "../components/i18n/lang/en.txt"
    REQUIRES
        app_runtime
        nimble_transport
        input_mapper
        nvs_flash
        nvs_recipe_storage
        ui_view
        viewesmart__bsp_knob_15_md50et
        esp_lvgl_adapter
        esp_timer
        heap
        lvgl
)
