#ifndef ESP_WIFI_GATEWAY_H
#define ESP_WIFI_GATEWAY_H

#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "wifi_manager.h"

typedef struct {
    void *context;
    void (*lock)(void *context);
    void (*unlock)(void *context);
} esp_gateway_lock_t;

typedef struct {
    wifi_manager_t *manager;
    esp_gateway_lock_t lock;
    esp_netif_t *ap_netif;
    esp_netif_t *sta_netif;
    esp_event_handler_instance_t wifi_event_handler;
    esp_event_handler_instance_t ip_event_handler;
    bool ap_active;
    bool sta_connected;
    bool sta_attempt_active;
    bool sta_connection_ready;
    bool intentional_disconnect;
    bool connect_pending;
    bool submission_pending;
    bool reconnect_pending;
    bool scan_hw_active;
    uint32_t reconnect_at;
    uint32_t ap_retry_at;
    wifi_credentials_t configured;
} esp_wifi_gateway_t;

esp_err_t esp_wifi_gateway_init(esp_wifi_gateway_t *gateway,
                                wifi_manager_t *manager,
                                const esp_gateway_lock_t *lock);
wifi_manager_result_t esp_wifi_gateway_submit(
    esp_wifi_gateway_t *gateway, const wifi_credentials_t *candidate,
    uint32_t now_ms);
void esp_wifi_gateway_process(esp_wifi_gateway_t *gateway, uint32_t now_ms);

#endif
