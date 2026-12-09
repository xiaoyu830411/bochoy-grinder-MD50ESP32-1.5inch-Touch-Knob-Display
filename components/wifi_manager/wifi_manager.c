#include "wifi_manager.h"

#include <stdio.h>
#include <string.h>

static bool scan_ssid_valid(const char ssid[WIFI_SSID_CAPACITY])
{
    if (memchr(ssid, '\0', WIFI_SSID_CAPACITY) == NULL || ssid[0] == '\0') {
        return false;
    }
    const size_t length = strlen(ssid);
    size_t i = 0;
    while (i < length) {
        const unsigned char first = (unsigned char)ssid[i];
        size_t continuation = 0;
        if (first < 0x80) {
            ++i;
            continue;
        }
        if (first >= 0xc2 && first <= 0xdf) {
            continuation = 1;
        } else if (first >= 0xe0 && first <= 0xef) {
            continuation = 2;
        } else if (first >= 0xf0 && first <= 0xf4) {
            continuation = 3;
        } else {
            return false;
        }
        if (length - i <= continuation) {
            return false;
        }
        if ((first == 0xe0 && (unsigned char)ssid[i + 1] < 0xa0) ||
            (first == 0xed && (unsigned char)ssid[i + 1] >= 0xa0) ||
            (first == 0xf0 && (unsigned char)ssid[i + 1] < 0x90) ||
            (first == 0xf4 && (unsigned char)ssid[i + 1] >= 0x90)) {
            return false;
        }
        for (size_t j = 1; j <= continuation; ++j) {
            const unsigned char byte = (unsigned char)ssid[i + j];
            if ((byte & 0xc0) != 0x80) {
                return false;
            }
        }
        i += continuation + 1;
    }
    return true;
}

wifi_manager_result_t wifi_manager_init(wifi_manager_t *manager,
                                        const recipe_storage_t *storage,
                                        const char *gateway_name,
                                        wifi_manager_random_fn random,
                                        void *random_context)
{
    memset(manager, 0, sizeof(*manager));
    if (random == NULL) {
        return WIFI_MANAGER_INVALID;
    }
    manager->random = random;
    manager->random_context = random_context;
    snprintf(manager->ap_name, sizeof(manager->ap_name), "%s", gateway_name);
    const wifi_credentials_result_t result = wifi_credentials_store_init(
        &manager->credentials, storage);
    return result == WIFI_CREDENTIALS_OK ? WIFI_MANAGER_OK
                                         : WIFI_MANAGER_STORAGE_ERROR;
}

void wifi_manager_start(wifi_manager_t *manager)
{
    if (manager->candidate_active) {
        return;
    }
    const wifi_credentials_t *saved = wifi_credentials_store_get(&manager->credentials);
    manager->ip[0] = '\0';
    if (saved == NULL) {
        manager->state = WIFI_STATE_UNCONFIGURED;
        manager->ssid[0] = '\0';
        return;
    }
    manager->state = WIFI_STATE_CONNECTING;
    snprintf(manager->ssid, sizeof(manager->ssid), "%s", saved->ssid);
}

wifi_manager_result_t wifi_manager_start_provisioning(wifi_manager_t *manager,
                                                       uint32_t now_ms)
{
    if (manager->random == NULL) {
        return WIFI_MANAGER_INVALID;
    }
    manager->provisioning_active = true;
    manager->provisioning_ready = false;
    manager->provisioning_failed = false;
    manager->provisioning_last_activity = now_ms;
    manager->provisioning_requested_at = now_ms;
    manager->candidate_active = false;
    manager->scan_state = WIFI_SCAN_IDLE;
    manager->scan_count = 0;
    memset(&manager->candidate, 0, sizeof(manager->candidate));
    for (size_t i = 0; i < WIFI_AP_PASSWORD_LENGTH; ++i) {
        manager->ap_password[i] = (char)('0' + manager->random(manager->random_context) % 10);
    }
    manager->ap_password[WIFI_AP_PASSWORD_LENGTH] = '\0';
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_submit(wifi_manager_t *manager,
                                          const wifi_credentials_t *candidate,
                                          uint32_t now_ms)
{
    if (!manager->provisioning_active) {
        return WIFI_MANAGER_IGNORED;
    }
    if (!wifi_credentials_valid(candidate)) {
        return WIFI_MANAGER_INVALID;
    }
    manager->candidate = *candidate;
    manager->candidate_active = true;
    manager->state = WIFI_STATE_CONNECTING;
    manager->ip[0] = '\0';
    snprintf(manager->ssid, sizeof(manager->ssid), "%s", candidate->ssid);
    manager->provisioning_last_activity = now_ms;
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_on_softap_started(wifi_manager_t *manager)
{
    if (!manager->provisioning_active) {
        return WIFI_MANAGER_IGNORED;
    }
    manager->provisioning_ready = true;
    manager->provisioning_failed = false;
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_on_softap_start_failed(wifi_manager_t *manager)
{
    if (!manager->provisioning_active) {
        return WIFI_MANAGER_IGNORED;
    }
    manager->provisioning_ready = false;
    manager->provisioning_failed = true;
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_request_scan(wifi_manager_t *manager,
                                                uint32_t now_ms)
{
    if (!manager->provisioning_active || !manager->provisioning_ready ||
        manager->candidate_active ||
        manager->scan_state == WIFI_SCAN_REQUESTED ||
        manager->scan_state == WIFI_SCAN_IN_PROGRESS) {
        return WIFI_MANAGER_IGNORED;
    }
    if ((manager->scan_state == WIFI_SCAN_READY ||
         manager->scan_state == WIFI_SCAN_FAILED) &&
        (uint32_t)(now_ms - manager->scan_last_requested) <
            WIFI_SCAN_MIN_INTERVAL_MS) {
        return WIFI_MANAGER_IGNORED;
    }
    manager->scan_state = WIFI_SCAN_REQUESTED;
    manager->scan_last_requested = now_ms;
    manager->scan_count = 0;
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_on_scan_started(wifi_manager_t *manager)
{
    if (!manager->provisioning_active ||
        manager->scan_state != WIFI_SCAN_REQUESTED) {
        return WIFI_MANAGER_IGNORED;
    }
    manager->scan_state = WIFI_SCAN_IN_PROGRESS;
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_on_scan_done(
    wifi_manager_t *manager, const wifi_scan_network_t *networks, size_t count)
{
    if (!manager->provisioning_active ||
        manager->scan_state != WIFI_SCAN_IN_PROGRESS) {
        return WIFI_MANAGER_IGNORED;
    }
    manager->scan_count = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!scan_ssid_valid(networks[i].ssid)) {
            continue;
        }
        size_t existing = 0;
        while (existing < manager->scan_count &&
               strcmp(manager->scan_results[existing].ssid, networks[i].ssid) != 0) {
            ++existing;
        }
        if (existing < manager->scan_count) {
            if (networks[i].rssi > manager->scan_results[existing].rssi) {
                manager->scan_results[existing] = networks[i];
            }
            continue;
        }
        if (manager->scan_count == WIFI_SCAN_MAX_RESULTS) {
            continue;
        }
        manager->scan_results[manager->scan_count++] = networks[i];
    }
    for (size_t i = 1; i < manager->scan_count; ++i) {
        const wifi_scan_network_t current = manager->scan_results[i];
        size_t position = i;
        while (position > 0 &&
               manager->scan_results[position - 1].rssi < current.rssi) {
            manager->scan_results[position] = manager->scan_results[position - 1];
            --position;
        }
        manager->scan_results[position] = current;
    }
    manager->scan_state = WIFI_SCAN_READY;
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_on_scan_failed(wifi_manager_t *manager)
{
    if (!manager->provisioning_active ||
        manager->scan_state != WIFI_SCAN_IN_PROGRESS) {
        return WIFI_MANAGER_IGNORED;
    }
    manager->scan_state = WIFI_SCAN_FAILED;
    manager->scan_count = 0;
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_on_connection_failed(wifi_manager_t *manager)
{
    if (manager->state != WIFI_STATE_CONNECTING &&
        manager->state != WIFI_STATE_CONNECTED) {
        return WIFI_MANAGER_IGNORED;
    }
    manager->state = WIFI_STATE_FAILED;
    manager->ip[0] = '\0';
    return WIFI_MANAGER_OK;
}

wifi_manager_result_t wifi_manager_on_got_ip(wifi_manager_t *manager,
                                             const char *ip)
{
    if (manager->state != WIFI_STATE_CONNECTING &&
        manager->state != WIFI_STATE_CONNECTED) {
        return WIFI_MANAGER_IGNORED;
    }
    if (ip == NULL || ip[0] == '\0' || memchr(ip, '\0', WIFI_IP_CAPACITY) == NULL) {
        return WIFI_MANAGER_INVALID;
    }
    if (manager->candidate_active) {
        const wifi_credentials_result_t save_result = wifi_credentials_store_save(
            &manager->credentials, &manager->candidate);
        if (save_result != WIFI_CREDENTIALS_OK) {
            return WIFI_MANAGER_STORAGE_ERROR;
        }
    }

    manager->state = WIFI_STATE_CONNECTED;
    snprintf(manager->ip, sizeof(manager->ip), "%s", ip);
    if (manager->candidate_active) {
        manager->provisioning_active = false;
        manager->provisioning_ready = false;
        manager->provisioning_failed = false;
        manager->candidate_active = false;
        manager->scan_state = WIFI_SCAN_IDLE;
        manager->scan_count = 0;
        memset(&manager->candidate, 0, sizeof(manager->candidate));
        memset(manager->ap_password, 0, sizeof(manager->ap_password));
    }
    return WIFI_MANAGER_OK;
}

void wifi_manager_touch_provisioning(wifi_manager_t *manager, uint32_t now_ms)
{
    if (manager->provisioning_active) {
        manager->provisioning_last_activity = now_ms;
    }
}

void wifi_manager_cancel_provisioning(wifi_manager_t *manager)
{
    const bool restore_saved = manager->candidate_active;
    manager->provisioning_active = false;
    manager->provisioning_ready = false;
    manager->provisioning_failed = false;
    manager->candidate_active = false;
    manager->scan_state = WIFI_SCAN_IDLE;
    manager->scan_count = 0;
    memset(&manager->candidate, 0, sizeof(manager->candidate));
    memset(manager->ap_password, 0, sizeof(manager->ap_password));
    if (restore_saved) {
        wifi_manager_start(manager);
    }
}

void wifi_manager_tick(wifi_manager_t *manager, uint32_t now_ms)
{
    if (manager->provisioning_active &&
        (uint32_t)(now_ms - manager->provisioning_last_activity) >=
            WIFI_PROVISIONING_TIMEOUT_MS) {
        wifi_manager_cancel_provisioning(manager);
    }
}
