set(UI_FONT_SOURCES
    "fonts/ui_font_cjk_12.c"
    "fonts/ui_font_cjk_14.c"
    "fonts/ui_font_cjk_15.c"
    "fonts/ui_font_cjk_15_medium.c"
    "fonts/ui_font_cjk_18.c"
    "fonts/ui_font_cjk_20.c"
    "fonts/ui_font_cjk_26_medium.c"
    "fonts/ui_font_cjk_30_medium.c"
    "fonts/ui_font_cjk_33_medium.c"
    "fonts/ui_font_cjk_42_medium.c"
    "fonts/ui_font_mono_13.c"
    "fonts/ui_font_mono_14.c"
    "fonts/ui_font_mono_16.c"
    "fonts/ui_font_mono_61.c"
    "fonts/ui_font_mono_77.c"
    "fonts/ui_font_mono_79.c"
    "fonts/ui_font_mono_89.c"
)
file(GLOB UI_ICON_SOURCES "icons/*.c")

idf_component_register(
    SRCS "ui_view.c" ${UI_FONT_SOURCES} ${UI_ICON_SOURCES}
    INCLUDE_DIRS "include"
    REQUIRES app_runtime device_font input_mapper lvgl
)
