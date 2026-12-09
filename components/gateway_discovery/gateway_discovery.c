#include "gateway_discovery.h"

#include <string.h>

static bool parse_ipv4(const char *text, uint8_t address[4])
{
    if (text == NULL) {
        return false;
    }
    for (uint8_t octet = 0; octet < 4; ++octet) {
        if (*text < '0' || *text > '9') {
            return false;
        }
        unsigned value = 0;
        uint8_t digits = 0;
        while (*text >= '0' && *text <= '9') {
            value = value * 10 + (unsigned)(*text - '0');
            ++text;
            ++digits;
            if (digits > 3 || value > 255) {
                return false;
            }
        }
        address[octet] = (uint8_t)value;
        if (octet < 3) {
            if (*text != '.') {
                return false;
            }
            ++text;
        } else if (*text != '\0') {
            return false;
        }
    }
    return true;
}

bool gateway_discovery_encode(const char *name, const char *ip, uint16_t port,
                              uint8_t *output, size_t *output_length)
{
    if (name == NULL || output == NULL || output_length == NULL) {
        return false;
    }
    size_t name_length = 0;
    while (name_length <= 14 && name[name_length] != '\0') {
        ++name_length;
    }
    if (name_length == 0 || name_length > 14) {
        return false;
    }

    size_t offset = 0;
    output[offset++] = 2;
    output[offset++] = 0x01;
    output[offset++] = 0x06;
    output[offset++] = (uint8_t)(name_length + 1);
    output[offset++] = 0x09;
    memcpy(output + offset, name, name_length);
    offset += name_length;

    if (ip != NULL && ip[0] != '\0') {
        uint8_t address[4];
        if (!parse_ipv4(ip, address)) {
            return false;
        }
        output[offset++] = 9;
        output[offset++] = 0x16;
        output[offset++] = (uint8_t)(GATEWAY_DISCOVERY_SERVICE_UUID & 0xffu);
        output[offset++] = (uint8_t)(GATEWAY_DISCOVERY_SERVICE_UUID >> 8);
        memcpy(output + offset, address, sizeof(address));
        offset += sizeof(address);
        output[offset++] = (uint8_t)(port >> 8);
        output[offset++] = (uint8_t)(port & 0xffu);
    }
    *output_length = offset;
    return true;
}
