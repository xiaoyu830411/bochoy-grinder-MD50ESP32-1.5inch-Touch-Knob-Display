#ifndef GATEWAY_DISCOVERY_H
#define GATEWAY_DISCOVERY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GATEWAY_DISCOVERY_SERVICE_UUID 0xFCB0u
#define GATEWAY_DISCOVERY_PAYLOAD_CAPACITY 29u
#define GATEWAY_DISCOVERY_API_PORT 8080u

bool gateway_discovery_encode(const char *name, const char *ip, uint16_t port,
                              uint8_t *output, size_t *output_length);

#endif
