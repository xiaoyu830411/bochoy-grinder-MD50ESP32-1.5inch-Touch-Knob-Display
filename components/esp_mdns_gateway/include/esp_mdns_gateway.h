#ifndef ESP_MDNS_GATEWAY_H
#define ESP_MDNS_GATEWAY_H

#include "esp_wifi_gateway.h"

typedef struct {
    wifi_manager_t *manager;
    esp_gateway_lock_t lock;
    bool active;
    volatile bool conflicted;
    uint32_t retry_at;
    char ip[WIFI_IP_CAPACITY];
} esp_mdns_gateway_t;

void esp_mdns_gateway_init(esp_mdns_gateway_t *gateway,
                           wifi_manager_t *manager,
                           const esp_gateway_lock_t *lock);
void esp_mdns_gateway_process(esp_mdns_gateway_t *gateway, uint32_t now_ms);

#endif
