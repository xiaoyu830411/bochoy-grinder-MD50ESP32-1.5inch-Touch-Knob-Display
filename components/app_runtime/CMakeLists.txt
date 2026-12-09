idf_component_register(
    SRCS "app_runtime.c"
    INCLUDE_DIRS "include"
    REQUIRES actions crystal_device demo_device grinder_session recipe_seed settings_store ui_controller wifi_manager
)
