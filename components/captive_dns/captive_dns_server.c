/*
 * Adapted from the ESP-IDF captive portal DNS example.
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#include "captive_dns_server.h"

#include "captive_dns.h"
#include "esp_log.h"
#include "lwip/sockets.h"

#include <errno.h>
#include <stdint.h>

#define DNS_PORT 53
#define DNS_QUERY_CAPACITY 512
#define DNS_REPLY_CAPACITY (DNS_QUERY_CAPACITY + 16)
#define DNS_TASK_STACK_SIZE 3072

static const char *tag = "captive_dns";

static void close_socket(captive_dns_server_t *server)
{
    const int socket_fd = server->socket_fd;
    server->socket_fd = -1;
    if (socket_fd >= 0) {
        shutdown(socket_fd, SHUT_RDWR);
        close(socket_fd);
    }
}

static void captive_dns_task(void *parameter)
{
    captive_dns_server_t *server = parameter;
    uint8_t query[DNS_QUERY_CAPACITY];
    uint8_t reply[DNS_REPLY_CAPACITY];

    const int socket_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (socket_fd < 0) {
        ESP_LOGE(tag, "Socket creation failed: %d", errno);
        goto done;
    }
    server->socket_fd = socket_fd;

    const struct timeval receive_timeout = {.tv_sec = 0, .tv_usec = 500000};
    (void)setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &receive_timeout,
                     sizeof(receive_timeout));
    const struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons(DNS_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(socket_fd, (const struct sockaddr *)&address, sizeof(address)) != 0) {
        ESP_LOGE(tag, "Bind to port 53 failed: %d", errno);
        goto done;
    }

    while (server->running) {
        struct sockaddr_in source;
        socklen_t source_length = sizeof(source);
        const int received = recvfrom(socket_fd, query, sizeof(query), 0,
                                      (struct sockaddr *)&source, &source_length);
        if (received < 0) {
            if (!server->running) {
                break;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            ESP_LOGW(tag, "Receive failed: %d", errno);
            break;
        }
        const size_t reply_length = captive_dns_build_reply(
            query, (size_t)received, reply, sizeof(reply));
        if (reply_length > 0) {
            (void)sendto(socket_fd, reply, reply_length, 0,
                         (const struct sockaddr *)&source, source_length);
        }
    }

done:
    if (server->socket_fd == socket_fd) {
        close_socket(server);
    }
    server->running = false;
    vTaskDelete(NULL);
}

esp_err_t captive_dns_start(captive_dns_server_t *server)
{
    if (server == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (server->task != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    server->socket_fd = -1;
    server->running = true;
    if (xTaskCreate(captive_dns_task, "captive_dns", DNS_TASK_STACK_SIZE,
                    server, tskIDLE_PRIORITY + 2, &server->task) != pdPASS) {
        server->running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void captive_dns_stop(captive_dns_server_t *server)
{
    if (server == NULL || server->task == NULL) {
        return;
    }
    server->running = false;
    close_socket(server);
    while (server->running) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    server->task = NULL;
}
