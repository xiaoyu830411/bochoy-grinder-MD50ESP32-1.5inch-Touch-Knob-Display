#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include "wifi_credentials.h"

#include <stddef.h>

#define WIFI_AP_PASSWORD_LENGTH 8
#define WIFI_IP_CAPACITY 16
#define WIFI_PROVISIONING_TIMEOUT_MS 600000u
#define WIFI_SCAN_MAX_RESULTS 20
#define WIFI_SCAN_MIN_INTERVAL_MS 2000u

typedef enum {
    WIFI_SCAN_IDLE = 0,
    WIFI_SCAN_REQUESTED,
    WIFI_SCAN_IN_PROGRESS,
    WIFI_SCAN_READY,
    WIFI_SCAN_FAILED
} wifi_scan_state_t;

typedef enum {
    WIFI_SCAN_AUTH_OPEN = 0,
    WIFI_SCAN_AUTH_PERSONAL,
    WIFI_SCAN_AUTH_UNSUPPORTED
} wifi_scan_auth_t;

typedef struct {
    char ssid[WIFI_SSID_CAPACITY];
    int8_t rssi;
    wifi_scan_auth_t auth;
} wifi_scan_network_t;

typedef enum {
    WIFI_STATE_UNCONFIGURED = 0,
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,
    WIFI_STATE_FAILED
} wifi_state_t;

typedef enum {
    WIFI_MANAGER_OK = 0,
    WIFI_MANAGER_INVALID,
    WIFI_MANAGER_IGNORED,
    WIFI_MANAGER_STORAGE_ERROR
} wifi_manager_result_t;

typedef uint32_t (*wifi_manager_random_fn)(void *context);

typedef struct {
    wifi_credentials_store_t credentials;
    wifi_manager_random_fn random;
    void *random_context;
    wifi_state_t state;
    char ssid[WIFI_SSID_CAPACITY];
    char ip[WIFI_IP_CAPACITY];
    bool provisioning_active;
    bool provisioning_ready;
    bool provisioning_failed;
    char ap_name[32];
    char ap_password[WIFI_AP_PASSWORD_LENGTH + 1];
    uint32_t provisioning_last_activity;
    uint32_t provisioning_requested_at;
    wifi_scan_state_t scan_state;
    uint32_t scan_last_requested;
    size_t scan_count;
    wifi_scan_network_t scan_results[WIFI_SCAN_MAX_RESULTS];
    bool candidate_active;
    wifi_credentials_t candidate;
} wifi_manager_t;

wifi_manager_result_t wifi_manager_init(wifi_manager_t *manager,
                                        const recipe_storage_t *storage,
                                        const char *gateway_name,
                                        wifi_manager_random_fn random,
                                        void *random_context);
void wifi_manager_start(wifi_manager_t *manager);
wifi_manager_result_t wifi_manager_start_provisioning(wifi_manager_t *manager,
                                                       uint32_t now_ms);
wifi_manager_result_t wifi_manager_submit(wifi_manager_t *manager,
                                          const wifi_credentials_t *candidate,
                                          uint32_t now_ms);
wifi_manager_result_t wifi_manager_on_softap_started(wifi_manager_t *manager);
wifi_manager_result_t wifi_manager_on_softap_start_failed(wifi_manager_t *manager);
wifi_manager_result_t wifi_manager_request_scan(wifi_manager_t *manager,
                                                uint32_t now_ms);
wifi_manager_result_t wifi_manager_on_scan_started(wifi_manager_t *manager);
wifi_manager_result_t wifi_manager_on_scan_done(
    wifi_manager_t *manager, const wifi_scan_network_t *networks, size_t count);
wifi_manager_result_t wifi_manager_on_scan_failed(wifi_manager_t *manager);
wifi_manager_result_t wifi_manager_on_connection_failed(wifi_manager_t *manager);
wifi_manager_result_t wifi_manager_on_got_ip(wifi_manager_t *manager,
                                             const char *ip);
void wifi_manager_touch_provisioning(wifi_manager_t *manager, uint32_t now_ms);
void wifi_manager_cancel_provisioning(wifi_manager_t *manager);
void wifi_manager_tick(wifi_manager_t *manager, uint32_t now_ms);

#endif
