#include "esp_wifi_gateway.h"

#include "display_dma.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "lwip/ip4_addr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STA_RECONNECT_DELAY_MS 1000u
#define SOFTAP_CHANNEL 1
#define SOFTAP_MAX_CONNECTIONS 4

static const char *tag = "wifi_gateway";

static uint32_t monotonic_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

static bool time_reached(uint32_t now_ms, uint32_t deadline)
{
    return (int32_t)(now_ms - deadline) >= 0;
}

static const wifi_credentials_t *desired_credentials(
    const esp_wifi_gateway_t *gateway)
{
    if (gateway->manager->candidate_active) {
        return &gateway->manager->candidate;
    }
    return wifi_credentials_store_get(&gateway->manager->credentials);
}

static bool same_credentials(const wifi_credentials_t *left,
                             const wifi_credentials_t *right)
{
    return strcmp(left->ssid, right->ssid) == 0 &&
           strcmp(left->password, right->password) == 0;
}

static esp_err_t configure_softap_address(esp_netif_t *ap)
{
    esp_ip4_addr_t ip;
    esp_ip4_addr_t gateway;
    esp_ip4_addr_t netmask;
    IP4_ADDR(&ip, 192, 168, 8, 1);
    IP4_ADDR(&gateway, 192, 168, 8, 1);
    IP4_ADDR(&netmask, 255, 255, 255, 0);
    const esp_netif_ip_info_t info = {
        .ip = ip,
        .gw = gateway,
        .netmask = netmask,
    };

    (void)esp_netif_dhcps_stop(ap);
    esp_err_t result = esp_netif_set_ip_info(ap, &info);
    if (result != ESP_OK) {
        return result;
    }
    return esp_netif_dhcps_start(ap);
}

static esp_err_t start_softap(esp_wifi_gateway_t *gateway)
{
    esp_err_t result = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (result != ESP_OK) {
        return result;
    }

    wifi_config_t config = {0};
    const size_t name_length = strlen(gateway->manager->ap_name);
    memcpy(config.ap.ssid, gateway->manager->ap_name, name_length);
    config.ap.ssid_len = (uint8_t)name_length;
    memcpy(config.ap.password, gateway->manager->ap_password,
           WIFI_AP_PASSWORD_LENGTH);
    config.ap.channel = SOFTAP_CHANNEL;
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    config.ap.max_connection = SOFTAP_MAX_CONNECTIONS;
    config.ap.pmf_cfg.capable = true;
    config.ap.pmf_cfg.required = false;

    result = esp_wifi_set_config(WIFI_IF_AP, &config);
    if (result != ESP_OK) {
        (void)esp_wifi_set_mode(WIFI_MODE_STA);
        return result;
    }
    gateway->ap_active = true;
    return ESP_OK;
}

static esp_err_t stop_softap(esp_wifi_gateway_t *gateway)
{
    const esp_err_t result = esp_wifi_set_mode(WIFI_MODE_STA);
    if (result == ESP_OK) {
        gateway->ap_active = false;
        memset(gateway->manager->ap_password, 0,
               sizeof(gateway->manager->ap_password));
    }
    return result;
}

static void schedule_reconnect(esp_wifi_gateway_t *gateway, uint32_t now_ms)
{
    if (!gateway->manager->provisioning_active &&
        wifi_credentials_store_has(&gateway->manager->credentials)) {
        gateway->reconnect_pending = true;
        gateway->reconnect_at = now_ms + STA_RECONNECT_DELAY_MS;
    }
}

static void connection_error(esp_wifi_gateway_t *gateway, esp_err_t error,
                             uint32_t now_ms)
{
    ESP_LOGW(tag, "STA connection operation failed: %s", esp_err_to_name(error));
    gateway->sta_attempt_active = false;
    gateway->sta_connection_ready = false;
    (void)wifi_manager_on_connection_failed(gateway->manager);
    schedule_reconnect(gateway, now_ms);
}

static esp_err_t start_connection(esp_wifi_gateway_t *gateway,
                                  const wifi_credentials_t *credentials)
{
    wifi_config_t config = {0};
    memcpy(config.sta.ssid, credentials->ssid, strlen(credentials->ssid));
    memcpy(config.sta.password, credentials->password,
           strlen(credentials->password));
    config.sta.pmf_cfg.capable = true;
    config.sta.pmf_cfg.required = false;

    esp_err_t result = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_wifi_connect();
    if (result == ESP_OK) {
        gateway->configured = *credentials;
        gateway->sta_attempt_active = true;
        gateway->sta_connection_ready = false;
        gateway->reconnect_pending = false;
    }
    return result;
}

static esp_err_t disconnect_sta(esp_wifi_gateway_t *gateway)
{
    if (gateway->lock.unlock != NULL) {
        gateway->lock.unlock(gateway->lock.context);
    }
    const esp_err_t result = esp_wifi_disconnect();
    if (gateway->lock.lock != NULL) {
        gateway->lock.lock(gateway->lock.context);
    }
    return result;
}

static void handle_disconnected(esp_wifi_gateway_t *gateway)
{
    gateway->sta_connected = false;
    gateway->sta_attempt_active = false;
    gateway->sta_connection_ready = false;
    if (gateway->intentional_disconnect) {
        gateway->intentional_disconnect = false;
        if (gateway->connect_pending) {
            gateway->connect_pending = false;
            const wifi_credentials_t *credentials = desired_credentials(gateway);
            if (credentials != NULL) {
                const esp_err_t result = start_connection(gateway, credentials);
                if (result != ESP_OK) {
                    connection_error(gateway, result, monotonic_ms());
                }
            }
        }
        return;
    }

    (void)wifi_manager_on_connection_failed(gateway->manager);
    schedule_reconnect(gateway, monotonic_ms());
}

static void handle_sta_connected(esp_wifi_gateway_t *gateway)
{
    if (gateway->sta_attempt_active && !gateway->intentional_disconnect &&
        !gateway->connect_pending) {
        gateway->sta_connection_ready = true;
    }
}

static void handle_got_ip(esp_wifi_gateway_t *gateway,
                          const ip_event_got_ip_t *event)
{
    const bool current_attempt =
        gateway->sta_attempt_active && gateway->sta_connection_ready;
    if (gateway->submission_pending || gateway->intentional_disconnect ||
        gateway->connect_pending ||
        (!gateway->sta_connected && !current_attempt)) {
        return;
    }

    char ip[WIFI_IP_CAPACITY];
    snprintf(ip, sizeof(ip), IPSTR, IP2STR(&event->ip_info.ip));
    gateway->sta_connected = true;
    gateway->sta_attempt_active = false;
    gateway->sta_connection_ready = false;
    gateway->reconnect_pending = false;
    const wifi_manager_result_t result = wifi_manager_on_got_ip(
        gateway->manager, ip);
    if (result != WIFI_MANAGER_OK && result != WIFI_MANAGER_IGNORED) {
        ESP_LOGE(tag, "STA address could not be committed");
        (void)wifi_manager_on_connection_failed(gateway->manager);
    }
}

static void handle_scan_done(esp_wifi_gateway_t *gateway)
{
    gateway->scan_hw_active = false;
    uint16_t count = 0;
    if (esp_wifi_scan_get_ap_num(&count) != ESP_OK) {
        if (gateway->manager->scan_state == WIFI_SCAN_IN_PROGRESS) {
            (void)wifi_manager_on_scan_failed(gateway->manager);
        }
        return;
    }

    wifi_ap_record_t *records = NULL;
    if (count > 0) {
        records = calloc(count, sizeof(*records));
        if (records == NULL) {
            if (gateway->manager->scan_state == WIFI_SCAN_IN_PROGRESS) {
                (void)wifi_manager_on_scan_failed(gateway->manager);
            }
            return;
        }
        if (esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) {
            free(records);
            if (gateway->manager->scan_state == WIFI_SCAN_IN_PROGRESS) {
                (void)wifi_manager_on_scan_failed(gateway->manager);
            }
            return;
        }
    }
    if (gateway->manager->scan_state != WIFI_SCAN_IN_PROGRESS) {
        free(records);
        return;
    }

    wifi_scan_network_t *networks = NULL;
    if (count > 0) {
        networks = calloc(count, sizeof(*networks));
        if (networks == NULL) {
            free(records);
            (void)wifi_manager_on_scan_failed(gateway->manager);
            return;
        }
    }
    for (size_t i = 0; i < count; ++i) {
        memcpy(networks[i].ssid, records[i].ssid, WIFI_SSID_CAPACITY);
        networks[i].ssid[WIFI_SSID_CAPACITY - 1] = '\0';
        networks[i].rssi = records[i].rssi;
        switch (records[i].authmode) {
        case WIFI_AUTH_OPEN:
            networks[i].auth = WIFI_SCAN_AUTH_OPEN;
            break;
        case WIFI_AUTH_WPA_PSK:
        case WIFI_AUTH_WPA2_PSK:
        case WIFI_AUTH_WPA_WPA2_PSK:
        case WIFI_AUTH_WPA3_PSK:
        case WIFI_AUTH_WPA2_WPA3_PSK:
            networks[i].auth = WIFI_SCAN_AUTH_PERSONAL;
            break;
        case WIFI_AUTH_WEP:
        case WIFI_AUTH_WPA2_ENTERPRISE:
        default:
            networks[i].auth = WIFI_SCAN_AUTH_UNSUPPORTED;
            break;
        }
    }
    (void)wifi_manager_on_scan_done(gateway->manager, networks, count);
    free(networks);
    free(records);
}

static void network_event(void *argument, esp_event_base_t event_base,
                          int32_t event_id, void *event_data)
{
    esp_wifi_gateway_t *gateway = argument;
    if (gateway->lock.lock != NULL) {
        gateway->lock.lock(gateway->lock.context);
    }
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_START) {
        if (gateway->manager->provisioning_active) {
            const uint32_t event_at = monotonic_ms();
            ESP_LOGI(tag, "softap_ap_start: request=%u event=%u elapsed_ms=%u",
                     (unsigned)gateway->manager->provisioning_requested_at,
                     (unsigned)event_at,
                     (unsigned)(event_at - gateway->manager->provisioning_requested_at));
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_SCAN_DONE) {
        handle_scan_done(gateway);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        handle_disconnected(gateway);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
        handle_sta_connected(gateway);
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        handle_got_ip(gateway, event_data);
    }
    if (gateway->lock.unlock != NULL) {
        gateway->lock.unlock(gateway->lock.context);
    }
}

esp_err_t esp_wifi_gateway_init(esp_wifi_gateway_t *gateway,
                                wifi_manager_t *manager,
                                const esp_gateway_lock_t *lock)
{
    memset(gateway, 0, sizeof(*gateway));
    gateway->manager = manager;
    if (lock != NULL) {
        gateway->lock = *lock;
    }

    esp_err_t result = esp_netif_init();
    if (result != ESP_OK) {
        return result;
    }
    result = esp_event_loop_create_default();
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) {
        return result;
    }

    gateway->ap_netif = esp_netif_create_default_wifi_ap();
    gateway->sta_netif = esp_netif_create_default_wifi_sta();
    if (gateway->ap_netif == NULL || gateway->sta_netif == NULL) {
        return ESP_ERR_NO_MEM;
    }
    result = configure_softap_address(gateway->ap_netif);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_netif_set_hostname(gateway->sta_netif, manager->ap_name);
    if (result != ESP_OK) {
        return result;
    }

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    result = esp_wifi_init(&init_config);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, network_event, gateway,
        &gateway->wifi_event_handler);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, network_event, gateway,
        &gateway->ip_event_handler);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_wifi_set_mode(WIFI_MODE_STA);
    if (result != ESP_OK) {
        return result;
    }
    return esp_wifi_start();
}

wifi_manager_result_t esp_wifi_gateway_submit(
    esp_wifi_gateway_t *gateway, const wifi_credentials_t *candidate,
    uint32_t now_ms)
{
    const wifi_manager_result_t result = wifi_manager_submit(
        gateway->manager, candidate, now_ms);
    if (result == WIFI_MANAGER_OK) {
        gateway->submission_pending = true;
        gateway->reconnect_pending = false;
    }
    return result;
}

void esp_wifi_gateway_process(esp_wifi_gateway_t *gateway, uint32_t now_ms)
{
    if (gateway->manager->provisioning_active) {
        if (!gateway->ap_active && time_reached(now_ms, gateway->ap_retry_at)) {
            ESP_LOGI(tag, "softap_begin: request=%u begin=%u elapsed_ms=%u",
                     (unsigned)gateway->manager->provisioning_requested_at,
                     (unsigned)now_ms,
                     (unsigned)(now_ms - gateway->manager->provisioning_requested_at));
            const esp_err_t result = start_softap(gateway);
            if (result == ESP_OK) {
                (void)wifi_manager_on_softap_started(gateway->manager);
                display_dma_log_memory("softap_started");
            } else {
                (void)wifi_manager_on_softap_start_failed(gateway->manager);
                display_dma_log_memory("softap_start_failed");
                ESP_LOGW(tag, "SoftAP start failed: %s", esp_err_to_name(result));
                gateway->ap_retry_at = now_ms + STA_RECONNECT_DELAY_MS;
            }
        }
    } else {
        gateway->ap_retry_at = 0;
        if (gateway->ap_active) {
            const esp_err_t result = stop_softap(gateway);
            if (result != ESP_OK) {
                ESP_LOGW(tag, "SoftAP stop failed: %s", esp_err_to_name(result));
            }
        }
    }

    if (gateway->manager->scan_state == WIFI_SCAN_REQUESTED &&
        !gateway->scan_hw_active) {
        const esp_err_t result = esp_wifi_scan_start(NULL, false);
        if (result == ESP_OK) {
            gateway->scan_hw_active = true;
            (void)wifi_manager_on_scan_started(gateway->manager);
        } else {
            (void)wifi_manager_on_scan_failed(gateway->manager);
            ESP_LOGW(tag, "Wi-Fi scan start failed: %s", esp_err_to_name(result));
        }
    }

    if (gateway->reconnect_pending && !gateway->manager->provisioning_active &&
        time_reached(now_ms, gateway->reconnect_at)) {
        gateway->reconnect_pending = false;
        wifi_manager_start(gateway->manager);
    }
    if (gateway->manager->state != WIFI_STATE_CONNECTING) {
        return;
    }
    if (gateway->scan_hw_active) {
        return;
    }

    const wifi_credentials_t *credentials = desired_credentials(gateway);
    if (credentials == NULL) {
        return;
    }
    const bool target_changed = !same_credentials(&gateway->configured,
                                                  credentials);
    if (gateway->intentional_disconnect || gateway->connect_pending) {
        return;
    }
    if (gateway->sta_connected || gateway->sta_attempt_active) {
        if (!gateway->submission_pending && !target_changed) {
            return;
        }
        gateway->submission_pending = false;
        gateway->intentional_disconnect = true;
        gateway->connect_pending = true;
        const esp_err_t result = disconnect_sta(gateway);
        if (result != ESP_OK && gateway->intentional_disconnect &&
            gateway->connect_pending) {
            gateway->intentional_disconnect = false;
            gateway->connect_pending = false;
            gateway->sta_connected = false;
            gateway->sta_attempt_active = false;
            const esp_err_t connect_result = start_connection(gateway, credentials);
            if (connect_result != ESP_OK) {
                connection_error(gateway, connect_result, now_ms);
            }
        }
        return;
    }

    gateway->submission_pending = false;
    const esp_err_t result = start_connection(gateway, credentials);
    if (result != ESP_OK) {
        connection_error(gateway, result, now_ms);
    }
}
