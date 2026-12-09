idf_component_register(
    SRCS "nimble_transport.c"
    INCLUDE_DIRS "include"
    REQUIRES bt crystal_device crystal_proto grinder_session freertos gateway_discovery
)
