/*
 * Adapted from the ESP-IDF captive portal DNS example.
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#include "captive_dns.h"

#include <string.h>

#define DNS_HEADER_SIZE 12u
#define DNS_ANSWER_SIZE 16u

static uint16_t read_be16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] << 8 | bytes[1]);
}

static void write_be16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value >> 8);
    bytes[1] = (uint8_t)value;
}

size_t captive_dns_build_reply(const uint8_t *query, size_t query_length,
                               uint8_t *reply, size_t reply_capacity)
{
    if (query == NULL || reply == NULL || query_length < DNS_HEADER_SIZE ||
        read_be16(query + 4) != 1 || (query[2] & 0x78) != 0) {
        return 0;
    }

    size_t offset = DNS_HEADER_SIZE;
    while (offset < query_length && query[offset] != 0) {
        const uint8_t label_length = query[offset];
        if (label_length > 63 || offset + 1u + label_length >= query_length) {
            return 0;
        }
        offset += 1u + label_length;
    }
    if (offset >= query_length || query_length - offset - 1u < 4u) {
        return 0;
    }
    const uint8_t *question = query + offset + 1u;
    if (read_be16(question) != 1 || read_be16(question + 2) != 1 ||
        query_length > reply_capacity ||
        DNS_ANSWER_SIZE > reply_capacity - query_length) {
        return 0;
    }

    memcpy(reply, query, query_length);
    reply[2] |= 0x80;
    reply[3] |= 0x80;
    write_be16(reply + 6, 1);
    uint8_t *answer = reply + query_length;
    static const uint8_t prefix[] = {
        0xc0, 0x0c, 0x00, 0x01, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x3c, 0x00, 0x04,
        192, 168, 8, 1,
    };
    memcpy(answer, prefix, sizeof(prefix));
    return query_length + sizeof(prefix);
}
