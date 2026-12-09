#include "esp_mdns_gateway.h"

#include "esp_log.h"
#include "mdns.h"

#include <stdio.h>
#include <string.h>

#define MDNS_RETRY_DELAY_MS 1000u

static const char *tag = "mdns_gateway";

static bool time_reached(uint32_t now_ms, uint32_t deadline)
{
    return (int32_t)(now_ms - deadline) >= 0;
}

static void hostname_changed(const char *hostname, void *context)
{
    esp_mdns_gateway_t *gateway = context;
    if (hostname == NULL || strcmp(hostname, "bochoy-gw") != 0) {
        gateway->conflicted = true;
        ESP_LOGW(tag, "mDNS name conflict; advertising disabled for this IP");
    }
}

static esp_err_t start_service(esp_mdns_gateway_t *gateway,
                               const char *instance_name)
{
    esp_err_t result = mdns_init();
    if (result != ESP_OK) {
        goto failed;
    }
    result = mdns_register_hostname_changed_callback(hostname_changed, gateway);
    if (result != ESP_OK) {
        goto failed;
    }
    result = mdns_hostname_set("bochoy-gw");
    if (result != ESP_OK) {
        goto failed;
    }
    result = mdns_instance_name_set(instance_name);
    if (result != ESP_OK) {
        goto failed;
    }
    result = mdns_service_add(NULL, "_http", "_tcp", 8080, NULL, 0);
    if (result != ESP_OK) {
        goto failed;
    }
    return ESP_OK;

failed:
    ESP_LOGW(tag, "mDNS start failed: %s", esp_err_to_name(result));
    mdns_free();
    return result;
}

void esp_mdns_gateway_init(esp_mdns_gateway_t *gateway,
                           wifi_manager_t *manager,
                           const esp_gateway_lock_t *lock)
{
    memset(gateway, 0, sizeof(*gateway));
    gateway->manager = manager;
    if (lock != NULL) {
        gateway->lock = *lock;
    }
}

void esp_mdns_gateway_process(esp_mdns_gateway_t *gateway, uint32_t now_ms)
{
    if (gateway->lock.lock != NULL) {
        gateway->lock.lock(gateway->lock.context);
    }
    const bool desired = gateway->manager->state == WIFI_STATE_CONNECTED &&
                         !gateway->manager->provisioning_active &&
                         gateway->manager->ip[0] != '\0';
    char ip[WIFI_IP_CAPACITY];
    char instance[sizeof(gateway->manager->ap_name)];
    snprintf(ip, sizeof(ip), "%s", gateway->manager->ip);
    snprintf(instance, sizeof(instance), "%s", gateway->manager->ap_name);
    if (gateway->lock.unlock != NULL) {
        gateway->lock.unlock(gateway->lock.context);
    }

    if (!desired) {
        if (gateway->active) {
            mdns_free();
            gateway->active = false;
        }
        gateway->conflicted = false;
        gateway->ip[0] = '\0';
        gateway->retry_at = 0;
        return;
    }

    if (strcmp(gateway->ip, ip) != 0) {
        if (gateway->active) {
            mdns_free();
            gateway->active = false;
        }
        snprintf(gateway->ip, sizeof(gateway->ip), "%s", ip);
        gateway->conflicted = false;
        gateway->retry_at = 0;
    }
    if (gateway->conflicted) {
        if (gateway->active) {
            mdns_free();
            gateway->active = false;
        }
        return;
    }
    if (!gateway->active && time_reached(now_ms, gateway->retry_at)) {
        const esp_err_t result = start_service(gateway, instance);
        gateway->active = result == ESP_OK;
        gateway->retry_at = now_ms + MDNS_RETRY_DELAY_MS;
    }
}
