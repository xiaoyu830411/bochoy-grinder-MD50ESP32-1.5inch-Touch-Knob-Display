/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#ifndef CAPTIVE_DNS_H
#define CAPTIVE_DNS_H

#include <stddef.h>
#include <stdint.h>

size_t captive_dns_build_reply(const uint8_t *query, size_t query_length,
                               uint8_t *reply, size_t reply_capacity);

#endif
