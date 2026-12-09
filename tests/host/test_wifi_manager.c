#include "wifi_manager.h"

#include "host_test.h"

#include <string.h>

typedef struct {
    char key[32];
    uint8_t data[128];
    size_t size;
    bool present;
    unsigned write_calls;
} test_storage_t;

static recipe_storage_result_t test_read(void *context, const char *key,
                                         void *output, size_t capacity,
                                         size_t *actual_size)
{
    test_storage_t *storage = context;
    if (!storage->present || strcmp(storage->key, key) != 0) {
        return RECIPE_STORAGE_NOT_FOUND;
    }
    if (capacity < storage->size) {
        return RECIPE_STORAGE_ERROR;
    }
    memcpy(output, storage->data, storage->size);
    *actual_size = storage->size;
    return RECIPE_STORAGE_OK;
}

static recipe_storage_result_t test_write(void *context, const char *key,
                                          const void *data, size_t size)
{
    test_storage_t *storage = context;
    ++storage->write_calls;
    if (size > sizeof(storage->data) || strlen(key) >= sizeof(storage->key)) {
        return RECIPE_STORAGE_ERROR;
    }
    memset(storage->key, 0, sizeof(storage->key));
    memset(storage->data, 0, sizeof(storage->data));
    strcpy(storage->key, key);
    memcpy(storage->data, data, size);
    storage->size = size;
    storage->present = true;
    return RECIPE_STORAGE_OK;
}

static void test_storage_init(test_storage_t *storage, recipe_storage_t *interface)
{
    memset(storage, 0, sizeof(*storage));
    *interface = (recipe_storage_t){
        .context = storage,
        .read = test_read,
        .write = test_write,
    };
}

static uint32_t sequential_random(void *context)
{
    uint32_t *next = context;
    return (*next)++;
}

static void failed_new_credentials_never_replace_the_saved_credentials(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_credentials_store_t initial;
    const wifi_credentials_t old_credentials = {
        .ssid = "OldNetwork",
        .password = "old-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_init(&initial, &interface));
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&initial, &old_credentials));
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);

    uint32_t random_value = 0;
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &random_value));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_TRUE(manager.provisioning_active);
    HOST_TEST_ASSERT_STREQ("BOCHOY-GW-8F2C", manager.ap_name);
    HOST_TEST_ASSERT_STREQ("01234567", manager.ap_password);

    const wifi_credentials_t candidate = {
        .ssid = "WrongNetwork",
        .password = "wrong-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_submit(&manager, &candidate, 200));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTING, manager.state);
    HOST_TEST_ASSERT_STREQ("WrongNetwork", manager.ssid);
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_connection_failed(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_FAILED, manager.state);
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);
    const wifi_credentials_t *saved = wifi_credentials_store_get(&manager.credentials);
    HOST_TEST_ASSERT_TRUE(saved != NULL);
    if (saved != NULL) {
        HOST_TEST_ASSERT_STREQ("OldNetwork", saved->ssid);
        HOST_TEST_ASSERT_STREQ("old-password", saved->password);
    }
    HOST_TEST_ASSERT_TRUE(manager.provisioning_active);
}

static void new_credentials_are_saved_only_after_an_ip_is_obtained(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    uint32_t random_value = 20;
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &random_value));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    const wifi_credentials_t candidate = {
        .ssid = "NewNetwork",
        .password = "new-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_submit(&manager, &candidate, 200));
    HOST_TEST_ASSERT_EQ_INT(0, storage.write_calls);
    HOST_TEST_ASSERT_TRUE(!wifi_credentials_store_has(&manager.credentials));

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&manager, "192.168.1.50"));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTED, manager.state);
    HOST_TEST_ASSERT_STREQ("NewNetwork", manager.ssid);
    HOST_TEST_ASSERT_STREQ("192.168.1.50", manager.ip);
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);
    const wifi_credentials_t *saved = wifi_credentials_store_get(&manager.credentials);
    HOST_TEST_ASSERT_TRUE(saved != NULL);
    if (saved != NULL) {
        HOST_TEST_ASSERT_STREQ("NewNetwork", saved->ssid);
        HOST_TEST_ASSERT_STREQ("new-password", saved->password);
    }
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_active);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_ready);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_failed);
    HOST_TEST_ASSERT_TRUE(!manager.candidate_active);
    HOST_TEST_ASSERT_EQ_INT('\0', manager.ap_password[0]);
}

static void provisioning_times_out_after_ten_minutes_without_activity(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    uint32_t random_value = 0;
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &random_value));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 1000));

    wifi_manager_tick(&manager, 1000 + WIFI_PROVISIONING_TIMEOUT_MS - 1);
    HOST_TEST_ASSERT_TRUE(manager.provisioning_active);
    wifi_manager_touch_provisioning(&manager, 1000 + WIFI_PROVISIONING_TIMEOUT_MS - 1);
    wifi_manager_tick(&manager, 1000 + WIFI_PROVISIONING_TIMEOUT_MS * 2 - 2);
    HOST_TEST_ASSERT_TRUE(manager.provisioning_active);
    wifi_manager_tick(&manager, 1000 + WIFI_PROVISIONING_TIMEOUT_MS * 2 - 1);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_active);
    HOST_TEST_ASSERT_EQ_INT('\0', manager.ap_password[0]);
    HOST_TEST_ASSERT_EQ_INT(0, storage.write_calls);
}

static void saved_credentials_start_and_reconnect_sta_without_opening_softap(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_credentials_store_t initial;
    const wifi_credentials_t saved = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_init(&initial, &interface));
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&initial, &saved));
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));

    wifi_manager_start(&manager);
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTING, manager.state);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", manager.ssid);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_active);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&manager, "192.168.1.60"));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTED, manager.state);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_connection_failed(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_FAILED, manager.state);

    wifi_manager_start(&manager);
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTING, manager.state);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", manager.ssid);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_active);
}

static void cancelling_a_candidate_attempt_restores_the_saved_sta_selection(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_credentials_store_t initial;
    const wifi_credentials_t saved = {
        .ssid = "OldNetwork",
        .password = "old-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_init(&initial, &interface));
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&initial, &saved));
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    const wifi_credentials_t candidate = {
        .ssid = "Candidate",
        .password = "candidate-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_submit(&manager, &candidate, 200));

    wifi_manager_cancel_provisioning(&manager);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_active);
    HOST_TEST_ASSERT_TRUE(!manager.candidate_active);
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTING, manager.state);
    HOST_TEST_ASSERT_STREQ("OldNetwork", manager.ssid);
    HOST_TEST_ASSERT_EQ_INT('\0', manager.ip[0]);
    HOST_TEST_ASSERT_EQ_INT('\0', manager.ap_password[0]);
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);
    HOST_TEST_ASSERT_STREQ("OldNetwork",
                           wifi_credentials_store_get(&manager.credentials)->ssid);
}

static void invalid_candidates_are_rejected_before_connection_or_storage(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    const wifi_credentials_t empty_ssid = {
        .password = "valid-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_INVALID,
                            wifi_manager_submit(&manager, &empty_ssid, 200));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_UNCONFIGURED, manager.state);
    HOST_TEST_ASSERT_TRUE(!manager.candidate_active);

    const wifi_credentials_t short_password = {
        .ssid = "HomeWiFi",
        .password = "short",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_INVALID,
                            wifi_manager_submit(&manager, &short_password, 201));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_UNCONFIGURED, manager.state);
    HOST_TEST_ASSERT_TRUE(!manager.candidate_active);
    HOST_TEST_ASSERT_EQ_INT(0, storage.write_calls);
    HOST_TEST_ASSERT_TRUE(manager.provisioning_active);
}

static void provisioning_rejects_a_missing_random_source(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;

    const wifi_manager_result_t result =
        wifi_manager_init(&manager, &interface, "BOCHOY-GW-8F2C", NULL, NULL);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_INVALID, result);
    if (result != WIFI_MANAGER_INVALID) {
        return;
    }
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_INVALID,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_active);
    HOST_TEST_ASSERT_EQ_INT('\0', manager.ap_password[0]);
}

static void a_dhcp_address_refresh_updates_ip_without_rewriting_credentials(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_credentials_store_t initial;
    const wifi_credentials_t saved = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_init(&initial, &interface));
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&initial, &saved));
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    wifi_manager_start(&manager);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&manager, "192.168.1.60"));
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&manager, "192.168.1.61"));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTED, manager.state);
    HOST_TEST_ASSERT_STREQ("192.168.1.61", manager.ip);
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);
}

static void softap_started_event_marks_the_active_session_ready(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_ready);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_failed);

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_TRUE(manager.provisioning_ready);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_failed);
}

static void softap_start_failure_is_visible_until_a_retry_succeeds(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_start_failed(&manager));
    HOST_TEST_ASSERT_TRUE(manager.provisioning_failed);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_ready);

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_TRUE(manager.provisioning_ready);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_failed);
}

static void restarting_provisioning_requires_a_new_softap_ready_event(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 200));
    HOST_TEST_ASSERT_TRUE(manager.provisioning_active);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_ready);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_failed);
}

static void cancelled_provisioning_ignores_late_softap_events(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    wifi_manager_cancel_provisioning(&manager);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_ready);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_failed);

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_IGNORED,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_IGNORED,
                            wifi_manager_on_softap_start_failed(&manager));
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_ready);
    HOST_TEST_ASSERT_TRUE(!manager.provisioning_failed);
}

static void provisioning_records_the_short_press_time_for_latency_diagnostics(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 12345));
    HOST_TEST_ASSERT_EQ_INT(12345, manager.provisioning_requested_at);
}

static void scan_requests_require_a_ready_softap_and_an_idle_candidate(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_IGNORED,
                            wifi_manager_request_scan(&manager, 101));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 110));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_REQUESTED, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_IN_PROGRESS, manager.scan_state);
}

static void scan_is_rejected_while_a_candidate_is_connecting(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_submit(
                                &manager,
                                &(wifi_credentials_t){.ssid = "HomeWiFi",
                                                      .password = "secret-password"},
                                120));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_IGNORED,
                            wifi_manager_request_scan(&manager, 121));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_IDLE, manager.scan_state);
}

static void scan_results_deduplicate_ssids_and_keep_the_strongest_signal(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 110));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    const wifi_scan_network_t networks[] = {
        {.ssid = "HomeWiFi", .rssi = -70, .auth = WIFI_SCAN_AUTH_PERSONAL},
        {.ssid = "Other", .rssi = -60, .auth = WIFI_SCAN_AUTH_PERSONAL},
        {.ssid = "HomeWiFi", .rssi = -40, .auth = WIFI_SCAN_AUTH_OPEN},
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_done(&manager, networks, 3));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_READY, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(2, manager.scan_count);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", manager.scan_results[0].ssid);
    HOST_TEST_ASSERT_EQ_INT(-40, manager.scan_results[0].rssi);
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_AUTH_OPEN, manager.scan_results[0].auth);
    HOST_TEST_ASSERT_STREQ("Other", manager.scan_results[1].ssid);
}

static void cancelling_provisioning_clears_scan_results_and_ignores_late_events(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 110));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    const wifi_scan_network_t network = {
        .ssid = "HomeWiFi", .rssi = -40, .auth = WIFI_SCAN_AUTH_PERSONAL,
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_done(&manager, &network, 1));
    wifi_manager_cancel_provisioning(&manager);
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_IDLE, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(0, manager.scan_count);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_IGNORED,
                            wifi_manager_on_scan_done(&manager, &network, 1));
    HOST_TEST_ASSERT_EQ_INT(0, manager.scan_count);
}

static void fresh_scan_results_are_reused_until_the_minimum_interval_elapses(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 1000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    const wifi_scan_network_t network = {
        .ssid = "HomeWiFi", .rssi = -40, .auth = WIFI_SCAN_AUTH_PERSONAL,
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_done(&manager, &network, 1));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_IGNORED,
                            wifi_manager_request_scan(&manager, 2999));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_READY, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(1, manager.scan_count);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 3000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_REQUESTED, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(0, manager.scan_count);
}

static void a_failed_scan_clears_results_and_can_be_retried(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 1000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_failed(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_FAILED, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(0, manager.scan_count);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 3000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_REQUESTED, manager.scan_state);
}

static void scan_results_omit_empty_unterminated_and_non_utf8_ssids(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 1000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    wifi_scan_network_t networks[4] = {
        {.ssid = "", .rssi = -10, .auth = WIFI_SCAN_AUTH_OPEN},
        {.ssid = "HomeWiFi", .rssi = -40, .auth = WIFI_SCAN_AUTH_PERSONAL},
        {.ssid = "\xff", .rssi = -20, .auth = WIFI_SCAN_AUTH_PERSONAL},
    };
    memset(networks[3].ssid, 'x', sizeof(networks[3].ssid));
    networks[3].rssi = -30;
    networks[3].auth = WIFI_SCAN_AUTH_PERSONAL;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_done(&manager, networks, 4));
    HOST_TEST_ASSERT_EQ_INT(1, manager.scan_count);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", manager.scan_results[0].ssid);
}

static void successful_provisioning_clears_scan_results(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 1000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    const wifi_scan_network_t network = {
        .ssid = "HomeWiFi", .rssi = -40, .auth = WIFI_SCAN_AUTH_PERSONAL,
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_done(&manager, &network, 1));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_submit(
                                &manager,
                                &(wifi_credentials_t){.ssid = "HomeWiFi",
                                                      .password = "secret-password"},
                                2000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&manager, "192.168.1.20"));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_IDLE, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(0, manager.scan_count);
}

static void restarting_provisioning_clears_the_previous_scan_results(void)
{
    test_storage_t storage;
    recipe_storage_t interface;
    test_storage_init(&storage, &interface);
    wifi_manager_t manager;
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&manager, &interface,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &(uint32_t){0}));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&manager, 1000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&manager));
    const wifi_scan_network_t network = {
        .ssid = "HomeWiFi", .rssi = -40, .auth = WIFI_SCAN_AUTH_PERSONAL,
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_done(&manager, &network, 1));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&manager, 2000));
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_IDLE, manager.scan_state);
    HOST_TEST_ASSERT_EQ_INT(0, manager.scan_count);
}

int main(void)
{
    HOST_TEST_RUN(failed_new_credentials_never_replace_the_saved_credentials);
    HOST_TEST_RUN(new_credentials_are_saved_only_after_an_ip_is_obtained);
    HOST_TEST_RUN(provisioning_times_out_after_ten_minutes_without_activity);
    HOST_TEST_RUN(saved_credentials_start_and_reconnect_sta_without_opening_softap);
    HOST_TEST_RUN(cancelling_a_candidate_attempt_restores_the_saved_sta_selection);
    HOST_TEST_RUN(invalid_candidates_are_rejected_before_connection_or_storage);
    HOST_TEST_RUN(provisioning_rejects_a_missing_random_source);
    HOST_TEST_RUN(a_dhcp_address_refresh_updates_ip_without_rewriting_credentials);
    HOST_TEST_RUN(softap_started_event_marks_the_active_session_ready);
    HOST_TEST_RUN(softap_start_failure_is_visible_until_a_retry_succeeds);
    HOST_TEST_RUN(restarting_provisioning_requires_a_new_softap_ready_event);
    HOST_TEST_RUN(cancelled_provisioning_ignores_late_softap_events);
    HOST_TEST_RUN(provisioning_records_the_short_press_time_for_latency_diagnostics);
    HOST_TEST_RUN(scan_requests_require_a_ready_softap_and_an_idle_candidate);
    HOST_TEST_RUN(scan_is_rejected_while_a_candidate_is_connecting);
    HOST_TEST_RUN(scan_results_deduplicate_ssids_and_keep_the_strongest_signal);
    HOST_TEST_RUN(cancelling_provisioning_clears_scan_results_and_ignores_late_events);
    HOST_TEST_RUN(fresh_scan_results_are_reused_until_the_minimum_interval_elapses);
    HOST_TEST_RUN(a_failed_scan_clears_results_and_can_be_retried);
    HOST_TEST_RUN(scan_results_omit_empty_unterminated_and_non_utf8_ssids);
    HOST_TEST_RUN(successful_provisioning_clears_scan_results);
    HOST_TEST_RUN(restarting_provisioning_clears_the_previous_scan_results);
    return host_test_report("wifi_manager");
}
