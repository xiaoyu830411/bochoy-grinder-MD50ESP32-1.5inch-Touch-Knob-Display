#include "provisioning_controller.h"

#include "cJSON.h"

#include <stdio.h>
#include <string.h>

static void literal_response(provisioning_controller_response_t *response,
                             unsigned status, const char *body)
{
    response->status = status;
    snprintf(response->body, sizeof(response->body), "%s", body);
}

static void error_response(provisioning_controller_response_t *response,
                           unsigned status, const char *code)
{
    response->status = status;
    snprintf(response->body, sizeof(response->body),
             "{\"error\":\"%s\"}", code);
}

static bool contains_nul_escape(const char *text, size_t length)
{
    bool in_string = false;
    for (size_t i = 0; i < length; ++i) {
        if (!in_string) {
            in_string = text[i] == '"';
            continue;
        }
        if (text[i] == '"') {
            in_string = false;
        } else if (text[i] == '\\' && i + 1 < length) {
            if (text[i + 1] == 'u' && i + 5 < length &&
                text[i + 2] == '0' && text[i + 3] == '0' &&
                text[i + 4] == '0' && text[i + 5] == '0') {
                return true;
            }
            ++i;
        }
    }
    return false;
}

static cJSON *parse_body(const provisioning_controller_request_t *request)
{
    if (request->body == NULL ||
        contains_nul_escape(request->body, request->body_length)) {
        return NULL;
    }
    const char *parse_end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(request->body, request->body_length,
                                            &parse_end, 0);
    if (root == NULL) {
        return NULL;
    }
    const char *body_end = request->body + request->body_length;
    while (parse_end < body_end && (*parse_end == ' ' || *parse_end == '\t' ||
                                    *parse_end == '\r' || *parse_end == '\n')) {
        ++parse_end;
    }
    if (parse_end != body_end) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

static bool copy_string(char *destination, size_t capacity,
                        const cJSON *value)
{
    if (!cJSON_IsString(value) || value->valuestring == NULL) {
        return false;
    }
    const size_t length = strlen(value->valuestring);
    if (length >= capacity) {
        return false;
    }
    memcpy(destination, value->valuestring, length + 1);
    return true;
}

static bool decode_credentials(const cJSON *root, wifi_credentials_t *candidate)
{
    if (!cJSON_IsObject(root)) {
        return false;
    }
    unsigned field_count = 0;
    for (const cJSON *field = root->child; field != NULL; field = field->next) {
        if (field->string == NULL ||
            (strcmp(field->string, "ssid") != 0 &&
             strcmp(field->string, "password") != 0)) {
            return false;
        }
        ++field_count;
    }
    if (field_count != 2) {
        return false;
    }

    memset(candidate, 0, sizeof(*candidate));
    return copy_string(candidate->ssid, sizeof(candidate->ssid),
                       cJSON_GetObjectItemCaseSensitive(root, "ssid")) &&
           copy_string(candidate->password, sizeof(candidate->password),
                       cJSON_GetObjectItemCaseSensitive(root, "password")) &&
           wifi_credentials_valid(candidate);
}

static const char *state_name(wifi_state_t state)
{
    switch (state) {
    case WIFI_STATE_UNCONFIGURED:
        return "unconfigured";
    case WIFI_STATE_CONNECTING:
        return "connecting";
    case WIFI_STATE_CONNECTED:
        return "connected";
    case WIFI_STATE_FAILED:
        return "failed";
    }
    return "unconfigured";
}

static void status_response(provisioning_controller_t *controller,
                            provisioning_controller_response_t *response,
                            unsigned status)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        error_response(response, 500, "internal_error");
        return;
    }
    cJSON_AddStringToObject(root, "state", state_name(controller->manager->state));
    cJSON_AddStringToObject(root, "ssid", controller->manager->ssid);
    cJSON_AddStringToObject(root, "ip", controller->manager->ip);
    if (!cJSON_PrintPreallocated(root, response->body, sizeof(response->body), 0)) {
        error_response(response, 500, "internal_error");
    } else {
        response->status = status;
    }
    cJSON_Delete(root);
}

static const char *scan_auth_name(wifi_scan_auth_t auth)
{
    switch (auth) {
    case WIFI_SCAN_AUTH_OPEN:
        return "open";
    case WIFI_SCAN_AUTH_PERSONAL:
        return "personal";
    case WIFI_SCAN_AUTH_UNSUPPORTED:
        return "unsupported";
    }
    return "unsupported";
}

static void scan_results_response(provisioning_controller_t *controller,
                                  provisioning_controller_response_t *response)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        error_response(response, 500, "internal_error");
        return;
    }
    const bool failed = controller->manager->scan_state == WIFI_SCAN_FAILED;
    cJSON_AddStringToObject(root, "state", failed ? "failed" : "ready");
    cJSON *networks = cJSON_AddArrayToObject(root, "networks");
    for (size_t i = 0; networks != NULL && i < controller->manager->scan_count; ++i) {
        const wifi_scan_network_t *network = &controller->manager->scan_results[i];
        cJSON *item = cJSON_CreateObject();
        if (item == NULL) {
            break;
        }
        cJSON_AddStringToObject(item, "ssid", network->ssid);
        cJSON_AddNumberToObject(item, "rssi", network->rssi);
        cJSON_AddStringToObject(item, "auth", scan_auth_name(network->auth));
        cJSON_AddItemToArray(networks, item);
    }
    if (!cJSON_PrintPreallocated(root, response->body, sizeof(response->body), 0)) {
        error_response(response, 500, "internal_error");
    } else {
        response->status = 200;
    }
    cJSON_Delete(root);
}

static void handle_scan(provisioning_controller_t *controller,
                        const provisioning_controller_request_t *request,
                        provisioning_controller_response_t *response)
{
    if (controller->manager->candidate_active ||
        !controller->manager->provisioning_ready) {
        error_response(response, 409, "scan_unavailable");
        return;
    }
    if (request->method != PROVISIONING_CONTROLLER_GET &&
        request->method != PROVISIONING_CONTROLLER_POST) {
        error_response(response, 404, "not_found");
        return;
    }
    if (request->method == PROVISIONING_CONTROLLER_POST ||
        controller->manager->scan_state == WIFI_SCAN_IDLE) {
        (void)wifi_manager_request_scan(controller->manager, request->now_ms);
    }
    if (controller->manager->scan_state == WIFI_SCAN_REQUESTED ||
        controller->manager->scan_state == WIFI_SCAN_IN_PROGRESS) {
        literal_response(response, 202, "{\"state\":\"scanning\"}");
        return;
    }
    scan_results_response(controller, response);
}

void provisioning_controller_init(provisioning_controller_t *controller,
                                  wifi_manager_t *manager,
                                  provisioning_controller_submit_fn submit,
                                  void *submit_context)
{
    controller->manager = manager;
    controller->submit = submit;
    controller->submit_context = submit_context;
}

void provisioning_controller_handle(
    provisioning_controller_t *controller,
    const provisioning_controller_request_t *request,
    provisioning_controller_response_t *response)
{
    if (request->path == NULL ||
        (strcmp(request->path, "/provision") != 0 &&
         strcmp(request->path, "/scan") != 0) ||
        !controller->manager->provisioning_active) {
        error_response(response, 404, "not_found");
        return;
    }
    wifi_manager_touch_provisioning(controller->manager, request->now_ms);
    if (strcmp(request->path, "/scan") == 0) {
        handle_scan(controller, request, response);
        return;
    }

    if (request->method == PROVISIONING_CONTROLLER_GET) {
        status_response(controller, response, 200);
        return;
    }
    if (request->method == PROVISIONING_CONTROLLER_DELETE) {
        wifi_manager_cancel_provisioning(controller->manager);
        literal_response(response, 200, "{\"ok\":true}");
        return;
    }
    if (request->method != PROVISIONING_CONTROLLER_POST) {
        error_response(response, 404, "not_found");
        return;
    }
    if (request->body_length > PROVISIONING_CONTROLLER_BODY_LIMIT) {
        error_response(response, 413, "body_too_large");
        return;
    }

    cJSON *root = parse_body(request);
    wifi_credentials_t candidate;
    if (root == NULL || !decode_credentials(root, &candidate)) {
        if (root != NULL) {
            cJSON_Delete(root);
        }
        error_response(response, 400, "invalid_request");
        return;
    }
    cJSON_Delete(root);
    if (controller->submit == NULL) {
        error_response(response, 500, "internal_error");
        return;
    }

    const wifi_manager_result_t result = controller->submit(
        controller->submit_context, &candidate, request->now_ms);
    if (result == WIFI_MANAGER_OK) {
        status_response(controller, response, 202);
    } else if (result == WIFI_MANAGER_INVALID) {
        error_response(response, 400, "invalid_request");
    } else if (result == WIFI_MANAGER_IGNORED) {
        error_response(response, 409, "provisioning_unavailable");
    } else {
        error_response(response, 500, "storage_error");
    }
}
