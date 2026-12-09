idf_component_register(
    SRCS "http_controller.c"
    INCLUDE_DIRS "include"
    REQUIRES actions grinder_device recipe_store settings_store json
)
