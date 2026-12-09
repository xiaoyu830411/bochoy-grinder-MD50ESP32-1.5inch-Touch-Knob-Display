#include "provisioning_controller.h"

#include "cJSON.h"
#include "host_test.h"

#include <string.h>

static recipe_storage_result_t empty_read(void *context, const char *key,
                                          void *output, size_t capacity,
                                          size_t *actual_size)
{
    (void)context;
    (void)key;
    (void)output;
    (void)capacity;
    (void)actual_size;
    return RECIPE_STORAGE_NOT_FOUND;
}

static recipe_storage_result_t successful_write(void *context, const char *key,
                                                const void *data, size_t size)
{
    (void)context;
    (void)key;
    (void)data;
    (void)size;
    return RECIPE_STORAGE_OK;
}

static uint32_t test_random(void *context)
{
    (void)context;
    return 7;
}

typedef struct {
    wifi_manager_t manager;
    provisioning_controller_t controller;
    unsigned submit_calls;
} provisioning_fixture_t;

static wifi_manager_result_t record_submit(void *context,
                                           const wifi_credentials_t *candidate,
                                           uint32_t now_ms)
{
    provisioning_fixture_t *fixture = context;
    ++fixture->submit_calls;
    return wifi_manager_submit(&fixture->manager, candidate, now_ms);
}

static void fixture_init(provisioning_fixture_t *fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    const recipe_storage_t storage = {
        .read = empty_read,
        .write = successful_write,
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&fixture->manager, &storage,
                                              "BOCHOY-GW-1234", test_random, NULL));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_start_provisioning(&fixture->manager, 10));
    provisioning_controller_init(&fixture->controller, &fixture->manager,
                                 record_submit, fixture);
}

static provisioning_controller_response_t request(
    provisioning_fixture_t *fixture, provisioning_controller_method_t method,
    const char *path, const char *body, size_t body_length, uint32_t now_ms)
{
    provisioning_controller_response_t response;
    provisioning_controller_handle(
        &fixture->controller,
        &(provisioning_controller_request_t){
            .method = method,
            .path = path,
            .body = body,
            .body_length = body_length,
            .now_ms = now_ms,
        },
        &response);
    return response;
}

static void valid_credentials_are_submitted_asynchronously(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char body[] = "{\"ssid\":\"HomeWiFi\",\"password\":\"secret-password\"}";
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body) - 1, 100);

    HOST_TEST_ASSERT_EQ_INT(202, response.status);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.submit_calls);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", fixture.manager.candidate.ssid);
    HOST_TEST_ASSERT_STREQ("secret-password", fixture.manager.candidate.password);
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTING, fixture.manager.state);
}

static void an_open_network_accepts_an_empty_password(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char body[] = "{\"ssid\":\"OpenNet\",\"password\":\"\"}";
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body) - 1, 100);

    HOST_TEST_ASSERT_EQ_INT(202, response.status);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.submit_calls);
    HOST_TEST_ASSERT_STREQ("", fixture.manager.candidate.password);
}

static void a_json_nul_escape_cannot_truncate_credentials(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char body[] = "{\"ssid\":\"HomeWiFi\",\"password\":\"secret-password\\u0000suffix\"}";
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body) - 1, 100);

    HOST_TEST_ASSERT_EQ_INT(400, response.status);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.submit_calls);
}

static void a_literal_backslash_u0000_is_not_a_nul_escape(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char body[] = "{\"ssid\":\"HomeWiFi\",\"password\":\"secret\\\\u0000pass\"}";
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body) - 1, 100);

    HOST_TEST_ASSERT_EQ_INT(202, response.status);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.submit_calls);
    HOST_TEST_ASSERT_STREQ("secret\\u0000pass", fixture.manager.candidate.password);
}

static void malformed_json_is_rejected_without_a_submission(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char body[] = "{\"ssid\":";
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body) - 1, 100);

    HOST_TEST_ASSERT_EQ_INT(400, response.status);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.submit_calls);
}

static void json_with_a_trailing_suffix_is_rejected(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char body[] = "{\"ssid\":\"HomeWiFi\",\"password\":\"secret-password\"}x";
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body) - 1, 100);

    HOST_TEST_ASSERT_EQ_INT(400, response.status);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.submit_calls);
}

static void invalid_or_unknown_fields_do_not_start_a_connection(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char short_password[] = "{\"ssid\":\"HomeWiFi\",\"password\":\"short12\"}";
    provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", short_password,
        sizeof(short_password) - 1, 100);
    HOST_TEST_ASSERT_EQ_INT(400, response.status);

    const char unknown[] = "{\"ssid\":\"HomeWiFi\",\"password\":\"secret-password\",\"start\":true}";
    response = request(&fixture, PROVISIONING_CONTROLLER_POST, "/provision",
                       unknown, sizeof(unknown) - 1, 100);
    HOST_TEST_ASSERT_EQ_INT(400, response.status);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.submit_calls);
}

static void an_oversized_provisioning_body_returns_413(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    char body[PROVISIONING_CONTROLLER_BODY_LIMIT + 1] = {0};
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body), 100);

    HOST_TEST_ASSERT_EQ_INT(413, response.status);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.submit_calls);
}

static void status_json_preserves_an_escaped_target_ssid(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const char body[] = "{\"ssid\":\"A\\\"B\",\"password\":\"secret-password\"}";
    (void)request(&fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
                  sizeof(body) - 1, 100);
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/provision", NULL, 0, 101);

    HOST_TEST_ASSERT_EQ_INT(200, response.status);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        const cJSON *state = cJSON_GetObjectItemCaseSensitive(root, "state");
        const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(root, "ssid");
        HOST_TEST_ASSERT_TRUE(cJSON_IsString(state));
        HOST_TEST_ASSERT_TRUE(cJSON_IsString(ssid));
        if (cJSON_IsString(state) && cJSON_IsString(ssid)) {
            HOST_TEST_ASSERT_STREQ("connecting", state->valuestring);
            HOST_TEST_ASSERT_STREQ("A\"B", ssid->valuestring);
        }
        cJSON_Delete(root);
    }
}

static void delete_cancels_the_local_provisioning_session(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_DELETE, "/provision", NULL, 0, 200);

    HOST_TEST_ASSERT_EQ_INT(200, response.status);
    HOST_TEST_ASSERT_TRUE(!fixture.manager.provisioning_active);
}

static void an_inactive_session_does_not_accept_credentials(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    wifi_manager_cancel_provisioning(&fixture.manager);
    const char body[] = "{\"ssid\":\"HomeWiFi\",\"password\":\"secret-password\"}";
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/provision", body,
        sizeof(body) - 1, 100);

    HOST_TEST_ASSERT_EQ_INT(404, response.status);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.submit_calls);
}

static void provisioning_requests_reset_the_inactivity_deadline(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/provision", NULL, 0, 12345);

    HOST_TEST_ASSERT_EQ_INT(200, response.status);
    HOST_TEST_ASSERT_EQ_INT(12345, fixture.manager.provisioning_last_activity);
}

static void unknown_provisioning_routes_return_404(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/api/v1/status", NULL, 0, 100);

    HOST_TEST_ASSERT_EQ_INT(404, response.status);
}

static void fixture_ready(provisioning_fixture_t *fixture)
{
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&fixture->manager));
}

static void complete_scan(provisioning_fixture_t *fixture,
                          const wifi_scan_network_t *networks, size_t count,
                          uint32_t now_ms)
{
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&fixture->manager, now_ms));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&fixture->manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_done(&fixture->manager, networks, count));
}

static void scan_get_automatically_starts_one_scan_and_polls_without_duplicating_it(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    fixture_ready(&fixture);
    provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/scan", NULL, 0, 100);
    HOST_TEST_ASSERT_EQ_INT(202, response.status);
    HOST_TEST_ASSERT_STREQ("{\"state\":\"scanning\"}", response.body);
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_REQUESTED, fixture.manager.scan_state);

    response = request(&fixture, PROVISIONING_CONTROLLER_GET, "/scan", NULL, 0, 101);
    HOST_TEST_ASSERT_EQ_INT(202, response.status);
    HOST_TEST_ASSERT_EQ_INT(100, fixture.manager.scan_last_requested);
}

static void scan_post_requests_a_fresh_scan(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    fixture_ready(&fixture);
    const wifi_scan_network_t network = {
        .ssid = "HomeWiFi", .rssi = -40, .auth = WIFI_SCAN_AUTH_PERSONAL,
    };
    complete_scan(&fixture, &network, 1, 100);
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_POST, "/scan", NULL, 0, 3000);

    HOST_TEST_ASSERT_EQ_INT(202, response.status);
    HOST_TEST_ASSERT_STREQ("{\"state\":\"scanning\"}", response.body);
    HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_REQUESTED, fixture.manager.scan_state);
}

static void ready_scan_json_preserves_ssids_and_auth_support(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    fixture_ready(&fixture);
    const wifi_scan_network_t networks[] = {
        {.ssid = "A\"B", .rssi = -40, .auth = WIFI_SCAN_AUTH_PERSONAL},
        {.ssid = "OpenNet", .rssi = -50, .auth = WIFI_SCAN_AUTH_OPEN},
        {.ssid = "Enterprise", .rssi = -60, .auth = WIFI_SCAN_AUTH_UNSUPPORTED},
    };
    complete_scan(&fixture, networks, 3, 100);
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/scan", NULL, 0, 101);

    HOST_TEST_ASSERT_EQ_INT(200, response.status);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root == NULL) {
        return;
    }
    const cJSON *state = cJSON_GetObjectItemCaseSensitive(root, "state");
    const cJSON *items = cJSON_GetObjectItemCaseSensitive(root, "networks");
    HOST_TEST_ASSERT_TRUE(cJSON_IsString(state));
    HOST_TEST_ASSERT_TRUE(cJSON_IsArray(items));
    if (cJSON_IsString(state) && cJSON_IsArray(items)) {
        HOST_TEST_ASSERT_STREQ("ready", state->valuestring);
        HOST_TEST_ASSERT_EQ_INT(3, cJSON_GetArraySize(items));
        const cJSON *first = cJSON_GetArrayItem(items, 0);
        HOST_TEST_ASSERT_STREQ("A\"B", cJSON_GetObjectItemCaseSensitive(
            first, "ssid")->valuestring);
        HOST_TEST_ASSERT_STREQ("personal", cJSON_GetObjectItemCaseSensitive(
            first, "auth")->valuestring);
        HOST_TEST_ASSERT_STREQ("open", cJSON_GetObjectItemCaseSensitive(
            cJSON_GetArrayItem(items, 1), "auth")->valuestring);
        HOST_TEST_ASSERT_STREQ("unsupported", cJSON_GetObjectItemCaseSensitive(
            cJSON_GetArrayItem(items, 2), "auth")->valuestring);
    }
    cJSON_Delete(root);
}

static void failed_scan_json_allows_the_page_to_offer_a_retry(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    fixture_ready(&fixture);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_request_scan(&fixture.manager, 100));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_started(&fixture.manager));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_scan_failed(&fixture.manager));
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/scan", NULL, 0, 101);

    HOST_TEST_ASSERT_EQ_INT(200, response.status);
    HOST_TEST_ASSERT_STREQ("{\"state\":\"failed\",\"networks\":[]}", response.body);
}

static void scan_routes_report_inactive_and_candidate_states(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    fixture_ready(&fixture);
    const wifi_credentials_t candidate = {
        .ssid = "HomeWiFi", .password = "secret-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_submit(&fixture.manager, &candidate, 100));
    provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/scan", NULL, 0, 101);
    HOST_TEST_ASSERT_EQ_INT(409, response.status);

    wifi_manager_cancel_provisioning(&fixture.manager);
    response = request(&fixture, PROVISIONING_CONTROLLER_GET, "/scan", NULL, 0, 102);
    HOST_TEST_ASSERT_EQ_INT(404, response.status);
}

static void a_full_scan_response_is_not_truncated(void)
{
    provisioning_fixture_t fixture;
    fixture_init(&fixture);
    fixture_ready(&fixture);
    wifi_scan_network_t networks[WIFI_SCAN_MAX_RESULTS];
    for (size_t i = 0; i < WIFI_SCAN_MAX_RESULTS; ++i) {
        memset(networks[i].ssid, 1, WIFI_SSID_CAPACITY - 1);
        networks[i].ssid[0] = (char)('a' + (int)i);
        networks[i].ssid[WIFI_SSID_CAPACITY - 1] = '\0';
        networks[i].rssi = (int8_t)(-20 - (int)i);
        networks[i].auth = WIFI_SCAN_AUTH_PERSONAL;
    }
    complete_scan(&fixture, networks, WIFI_SCAN_MAX_RESULTS, 100);
    const provisioning_controller_response_t response = request(
        &fixture, PROVISIONING_CONTROLLER_GET, "/scan", NULL, 0, 101);

    HOST_TEST_ASSERT_EQ_INT(200, response.status);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        const cJSON *items = cJSON_GetObjectItemCaseSensitive(root, "networks");
        HOST_TEST_ASSERT_TRUE(cJSON_IsArray(items));
        if (cJSON_IsArray(items)) {
            HOST_TEST_ASSERT_EQ_INT(WIFI_SCAN_MAX_RESULTS, cJSON_GetArraySize(items));
        }
        cJSON_Delete(root);
    }
}

int main(void)
{
    HOST_TEST_RUN(valid_credentials_are_submitted_asynchronously);
    HOST_TEST_RUN(an_open_network_accepts_an_empty_password);
    HOST_TEST_RUN(a_json_nul_escape_cannot_truncate_credentials);
    HOST_TEST_RUN(a_literal_backslash_u0000_is_not_a_nul_escape);
    HOST_TEST_RUN(malformed_json_is_rejected_without_a_submission);
    HOST_TEST_RUN(json_with_a_trailing_suffix_is_rejected);
    HOST_TEST_RUN(invalid_or_unknown_fields_do_not_start_a_connection);
    HOST_TEST_RUN(an_oversized_provisioning_body_returns_413);
    HOST_TEST_RUN(status_json_preserves_an_escaped_target_ssid);
    HOST_TEST_RUN(delete_cancels_the_local_provisioning_session);
    HOST_TEST_RUN(an_inactive_session_does_not_accept_credentials);
    HOST_TEST_RUN(provisioning_requests_reset_the_inactivity_deadline);
    HOST_TEST_RUN(unknown_provisioning_routes_return_404);
    HOST_TEST_RUN(scan_get_automatically_starts_one_scan_and_polls_without_duplicating_it);
    HOST_TEST_RUN(scan_post_requests_a_fresh_scan);
    HOST_TEST_RUN(ready_scan_json_preserves_ssids_and_auth_support);
    HOST_TEST_RUN(failed_scan_json_allows_the_page_to_offer_a_retry);
    HOST_TEST_RUN(scan_routes_report_inactive_and_candidate_states);
    HOST_TEST_RUN(a_full_scan_response_is_not_truncated);
    return host_test_report("provisioning_controller");
}
