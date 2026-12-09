/*
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#ifndef CAPTIVE_DNS_SERVER_H
#define CAPTIVE_DNS_SERVER_H

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdbool.h>

typedef struct {
    TaskHandle_t task;
    int socket_fd;
    volatile bool running;
} captive_dns_server_t;

esp_err_t captive_dns_start(captive_dns_server_t *server);
void captive_dns_stop(captive_dns_server_t *server);

#endif
