idf_component_register(
    SRCS "grinder_session.c"
    INCLUDE_DIRS "include"
    REQUIRES crystal_proto grinder_device settings_store
)
