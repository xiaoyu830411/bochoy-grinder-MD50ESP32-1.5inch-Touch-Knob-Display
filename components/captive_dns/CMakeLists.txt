idf_component_register(
    SRCS "captive_dns.c" "captive_dns_server.c"
    INCLUDE_DIRS "include"
    REQUIRES freertos lwip log
)
