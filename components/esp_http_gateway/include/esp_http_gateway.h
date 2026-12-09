#ifndef ESP_HTTP_GATEWAY_H
#define ESP_HTTP_GATEWAY_H

#include "captive_dns_server.h"
#include "esp_http_server.h"
#include "esp_wifi_gateway.h"
#include "http_controller.h"
#include "i18n.h"
#include "provisioning_controller.h"

typedef struct esp_http_gateway esp_http_gateway_t;

typedef struct {
    esp_http_gateway_t *gateway;
    httpd_handle_t handle;
    bool provisioning;
    esp_err_t result;
} esp_http_stop_request_t;

struct esp_http_gateway {
    esp_wifi_gateway_t *wifi;
    http_controller_t *api;
    i18n_t *i18n;
    esp_gateway_lock_t lock;
    provisioning_controller_t provisioning;
    captive_dns_server_t dns;
    httpd_handle_t provisioning_server;
    httpd_handle_t api_server;
    bool provisioning_stopping;
    bool api_stopping;
    esp_http_stop_request_t provisioning_stop;
    esp_http_stop_request_t api_stop;
    uint32_t provisioning_retry_at;
    uint32_t api_retry_at;
};

void esp_http_gateway_init(esp_http_gateway_t *gateway,
                           esp_wifi_gateway_t *wifi,
                           http_controller_t *api, i18n_t *i18n,
                           const esp_gateway_lock_t *lock);
void esp_http_gateway_process(esp_http_gateway_t *gateway, uint32_t now_ms);

#endif
