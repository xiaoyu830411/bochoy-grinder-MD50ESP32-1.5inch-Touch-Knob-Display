idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS ""
    EMBED_TXTFILES
        "../components/i18n/lang/zh.txt"
        "../components/i18n/lang/en.txt"
    REQUIRES
        app_runtime
        diag_periodic
        display_dma
        esp_wifi_gateway
        esp_http_gateway
        esp_mdns_gateway
        http_controller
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
