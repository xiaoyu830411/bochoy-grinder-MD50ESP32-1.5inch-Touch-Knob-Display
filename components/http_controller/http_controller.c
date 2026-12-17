#include "http_controller.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void http_controller_init(http_controller_t *controller, actions_t *actions,
                          recipe_store_t *store, grinder_device_t *device,
                          settings_store_t *settings, const char *name)
{
    controller->actions = actions;
    controller->store = store;
    controller->device = device;
    controller->settings = settings;
    controller->name = name;
}

static void respond_json(http_controller_response_t *response, int status_code,
                         cJSON *root)
{
    char *json = root == NULL ? NULL : cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (json == NULL) {
        response->status_code = 500;
        response->body_length = 0;
        response->body[0] = '\0';
        return;
    }

    const size_t length = strlen(json);
    if (length >= response->body_capacity) {
        response->status_code = 500;
        response->body_length = 0;
        response->body[0] = '\0';
        cJSON_free(json);
        return;
    }

    memcpy(response->body, json, length + 1);
    response->body_length = length;
    response->status_code = status_code;
    cJSON_free(json);
}

static cJSON *recipe_to_json(const recipe_t *recipe)
{
    cJSON *root = cJSON_CreateObject();
    if (recipe->id[0] != '\0') {
        cJSON_AddStringToObject(root, "id", recipe->id);
    }
    if (recipe->source[0] != '\0') {
        cJSON_AddStringToObject(root, "source", recipe->source);
    }
    cJSON_AddStringToObject(root, "name", recipe->name);
    cJSON *steps = cJSON_AddArrayToObject(root, "steps");
    for (uint8_t i = 0; i < recipe->step_count; ++i) {
        const recipe_step_t *source = &recipe->steps[i];
        cJSON *step = cJSON_CreateObject();
        if (source->label[0] != '\0') {
            cJSON_AddStringToObject(step, "label", source->label);
        }
        cJSON_AddNumberToObject(step, "grindSetting", source->grind_setting);
        cJSON_AddNumberToObject(step, "motorValue", source->motor_value);
        cJSON_AddNumberToObject(step, "feedValue", source->feed_value);
        if (source->has_reference_dose) {
            cJSON_AddNumberToObject(step, "referenceDoseGrams",
                                    source->reference_dose_tenths / 10.0);
        }
        cJSON_AddItemToArray(steps, step);
    }
    return root;
}

static void handle_get_recipes(const http_controller_t *controller,
                               http_controller_response_t *response)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *recipes = cJSON_AddArrayToObject(root, "recipes");
    for (uint8_t i = 0; i < recipe_store_persistent_count(controller->store); ++i) {
        cJSON_AddItemToArray(
            recipes, recipe_to_json(recipe_store_persistent_at(controller->store, i)));
    }
    const recipe_t *free_recipe = recipe_store_free(controller->store);
    if (free_recipe == NULL) {
        cJSON_AddNullToObject(root, "free");
    } else {
        cJSON_AddItemToObject(root, "free", recipe_to_json(free_recipe));
    }
    respond_json(response, 200, root);
}

static bool copy_text(const cJSON *parent, const char *key, char *output,
                      size_t capacity, bool required)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parent, key);
    if (item == NULL) {
        return !required;
    }
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return false;
    }

    const size_t length = strlen(item->valuestring);
    if (length >= capacity) {
        return false;
    }
    memcpy(output, item->valuestring, length + 1);
    return true;
}

static bool read_integer(const cJSON *parent, const char *key, int32_t *output)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parent, key);
    if (!cJSON_IsNumber(item) || item->valuedouble < INT32_MIN ||
        item->valuedouble > INT32_MAX) {
        return false;
    }

    const int32_t value = (int32_t)item->valuedouble;
    if ((double)value != item->valuedouble) {
        return false;
    }
    *output = value;
    return true;
}

static bool parse_step(const cJSON *json, recipe_step_t *step)
{
    memset(step, 0, sizeof(*step));
    if (!cJSON_IsObject(json) ||
        !copy_text(json, "label", step->label, sizeof(step->label), false) ||
        !read_integer(json, "grindSetting", &step->grind_setting) ||
        !read_integer(json, "motorValue", &step->motor_value) ||
        !read_integer(json, "feedValue", &step->feed_value)) {
        return false;
    }

    const cJSON *dose = cJSON_GetObjectItemCaseSensitive(json, "referenceDoseGrams");
    if (dose != NULL) {
        if (!cJSON_IsNumber(dose)) {
            return false;
        }
        step->has_reference_dose = true;
        const double scaled = dose->valuedouble * 10.0;
        if (scaled >= 1.0 && scaled <= 2000.0) {
            const uint16_t tenths = (uint16_t)scaled;
            if ((double)tenths != scaled) {
                return false;
            }
            step->reference_dose_tenths = tenths;
        }
    }
    return true;
}

static bool parse_recipe(const cJSON *json, recipe_t *recipe)
{
    memset(recipe, 0, sizeof(*recipe));
    if (!cJSON_IsObject(json) ||
        !copy_text(json, "id", recipe->id, sizeof(recipe->id), false) ||
        !copy_text(json, "source", recipe->source, sizeof(recipe->source), false) ||
        !copy_text(json, "name", recipe->name, sizeof(recipe->name), true)) {
        return false;
    }

    const cJSON *steps = cJSON_GetObjectItemCaseSensitive(json, "steps");
    if (!cJSON_IsArray(steps)) {
        return false;
    }
    const int count = cJSON_GetArraySize(steps);
    if (count < 1 || count > RECIPE_MAX_STEPS) {
        return false;
    }
    recipe->step_count = (uint8_t)count;
    for (int i = 0; i < count; ++i) {
        if (!parse_step(cJSON_GetArrayItem(steps, i), &recipe->steps[i])) {
            return false;
        }
    }
    return true;
}

static void respond_error(http_controller_response_t *response, int status_code,
                          const char *error)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "error", error);
    respond_json(response, status_code, root);
}

static void respond_validation(http_controller_response_t *response,
                               const char *details)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "error", "validation");
    cJSON_AddStringToObject(root, "details", details);
    respond_json(response, 400, root);
}

static void respond_replace_result(const http_controller_t *controller,
                                   http_controller_response_t *response,
                                   actions_result_t result, uint8_t count)
{
    if (result == ACTIONS_RESULT_OK) {
        cJSON *root = cJSON_CreateObject();
        cJSON_AddTrueToObject(root, "ok");
        cJSON_AddNumberToObject(root, "count", count);
        respond_json(response, 200, root);
        return;
    }

    if (result == ACTIONS_RESULT_GATEWAY_BUSY) {
        const actions_status_t status = actions_status(controller->actions);
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "error", "gateway_busy");
        cJSON_AddStringToObject(root, "activity", "playback");
        cJSON_AddStringToObject(root, "recipe",
                                status.run_recipe == NULL ? "" : status.run_recipe->name);
        cJSON_AddNumberToObject(root, "step", status.run_step_index + 1);
        cJSON_AddNumberToObject(root, "steps", status.run_step_count);
        respond_json(response, 503, root);
        return;
    }

    switch (result) {
    case ACTIONS_RESULT_TOO_MANY:
        respond_error(response, 400, "too_many");
        break;
    case ACTIONS_RESULT_STORAGE_ERROR:
        respond_error(response, 500, "storage_error");
        break;
    default:
        respond_validation(response, "recipe validation failed");
        break;
    }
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

static cJSON *parse_json_body(const http_controller_request_t *request)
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

static bool recipe_id_in_use(const recipe_t *recipes, int count,
                             const char *id, int skip)
{
    for (int i = 0; i < count; ++i) {
        if (i != skip && strcmp(recipes[i].id, id) == 0) {
            return true;
        }
    }
    return false;
}

static void generate_missing_ids(recipe_t *recipes, int count)
{
    for (int i = 0; i < count; ++i) {
        if (recipes[i].id[0] != '\0') {
            continue;
        }
        int suffix = i + 1;
        do {
            snprintf(recipes[i].id, sizeof(recipes[i].id), "gw-%d", suffix);
            ++suffix;
        } while (recipe_id_in_use(recipes, count, recipes[i].id, i));
    }
}

static void handle_put_recipes(http_controller_t *controller,
                               const http_controller_request_t *request,
                               http_controller_response_t *response)
{
    cJSON *root = parse_json_body(request);
    const cJSON *items = cJSON_GetObjectItemCaseSensitive(root, "recipes");
    if (!cJSON_IsArray(items)) {
        cJSON_Delete(root);
        respond_validation(response, "expected a recipes array");
        return;
    }

    const int count = cJSON_GetArraySize(items);
    if (count > RECIPE_STORE_MAX_PERSISTENT) {
        cJSON_Delete(root);
        cJSON *error = cJSON_CreateObject();
        cJSON_AddStringToObject(error, "error", "too_many");
        cJSON_AddNumberToObject(error, "max", RECIPE_STORE_MAX_PERSISTENT);
        respond_json(response, 400, error);
        return;
    }

    recipe_t *recipes = calloc(RECIPE_STORE_MAX_PERSISTENT, sizeof(*recipes));
    if (recipes == NULL) {
        cJSON_Delete(root);
        respond_error(response, 500, "storage_error");
        return;
    }
    for (int i = 0; i < count; ++i) {
        if (!parse_recipe(cJSON_GetArrayItem(items, i), &recipes[i])) {
            free(recipes);
            cJSON_Delete(root);
            respond_validation(response, "invalid recipe or step field");
            return;
        }
    }
    generate_missing_ids(recipes, count);
    cJSON_Delete(root);

    const actions_result_t result = actions_replace_persistent(
        controller->actions, recipes, (uint8_t)count);
    free(recipes);
    respond_replace_result(controller, response, result, (uint8_t)count);
}

static void handle_put_temporary(http_controller_t *controller,
                                 const http_controller_request_t *request,
                                 http_controller_response_t *response)
{
    cJSON *root = parse_json_body(request);
    recipe_t *recipe = calloc(1, sizeof(*recipe));
    if (recipe == NULL) {
        cJSON_Delete(root);
        respond_error(response, 500, "storage_error");
        return;
    }
    if (!parse_recipe(root, recipe)) {
        free(recipe);
        cJSON_Delete(root);
        respond_validation(response, "invalid recipe or step field");
        return;
    }
    if (recipe->id[0] == '\0') {
        strcpy(recipe->id, "gw-free");
    }
    cJSON_Delete(root);

    const actions_result_t result = actions_set_free(controller->actions, recipe);
    free(recipe);
    respond_replace_result(controller, response, result, 1);
}

static void add_nullable_number(cJSON *object, const char *key, bool valid,
                                uint16_t value)
{
    if (valid) {
        cJSON_AddNumberToObject(object, key, value);
    } else {
        cJSON_AddNullToObject(object, key);
    }
}

static void add_grinder_status(const http_controller_t *controller, cJSON *root)
{
    grinder_snapshot_t snapshot;
    grinder_device_get_snapshot(controller->device, &snapshot);
    cJSON *grinder = cJSON_AddObjectToObject(root, "grinder");
    cJSON_AddBoolToObject(grinder, "connected", snapshot.connected);

    const settings_grinder_t *paired = controller->settings == NULL
                                           ? NULL
                                           : settings_store_paired_grinder(
                                                 controller->settings);
    if (snapshot.connected && paired != NULL) {
        char address[18];
        snprintf(address, sizeof(address), "%02X:%02X:%02X:%02X:%02X:%02X",
                 paired->address[5], paired->address[4], paired->address[3],
                 paired->address[2], paired->address[1], paired->address[0]);
        cJSON_AddStringToObject(grinder, "name", paired->name);
        cJSON_AddStringToObject(grinder, "address", address);
    } else {
        cJSON_AddNullToObject(grinder, "name");
        cJSON_AddNullToObject(grinder, "address");
    }

    const bool connected = snapshot.connected;
    add_nullable_number(grinder, "sysState",
                        connected && snapshot.sys_state_valid, snapshot.sys_state);
    add_nullable_number(grinder, "servoAngle",
                        connected && snapshot.current_grind_valid,
                        snapshot.current_grind);
    add_nullable_number(grinder, "tfAngle", connected && snapshot.target_grind_valid,
                        snapshot.target_grind);
    add_nullable_number(grinder, "mtRpm", connected && snapshot.motor_valid,
                        snapshot.motor);
    add_nullable_number(grinder, "xdRpm", connected && snapshot.feed_valid,
                        snapshot.feed);
}

static void handle_status(const http_controller_t *controller,
                          http_controller_response_t *response)
{
    const actions_status_t status = actions_status(controller->actions);
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device", "bochoy-gw");
    cJSON_AddStringToObject(root, "name", controller->name);
    cJSON_AddNumberToObject(root, "protocolVersion", 1);
    cJSON_AddStringToObject(root, "firmware", BOCHOY_FIRMWARE_VERSION);
    cJSON_AddBoolToObject(root, "busy", status.recipe_run_active);
    if (status.recipe_run_active) {
        cJSON_AddStringToObject(root, "activity", "playback");
    } else {
        cJSON_AddNullToObject(root, "activity");
    }
    add_grinder_status(controller, root);
    cJSON *recipes = cJSON_AddObjectToObject(root, "recipes");
    cJSON_AddNumberToObject(recipes, "persistentCount",
                            recipe_store_persistent_count(controller->store));
    cJSON_AddNumberToObject(recipes, "maxPersistent", RECIPE_STORE_MAX_PERSISTENT);
    cJSON_AddBoolToObject(recipes, "hasFree",
                          recipe_store_free(controller->store) != NULL);
    if (status.recipe_run_active) {
        cJSON *playback = cJSON_AddObjectToObject(root, "playback");
        cJSON_AddStringToObject(playback, "recipe",
                                status.run_recipe == NULL ? "" : status.run_recipe->name);
        cJSON_AddNumberToObject(playback, "step", status.run_step_index + 1);
        cJSON_AddNumberToObject(playback, "steps", status.run_step_count);
        const char *phase = "syncing";
        if (status.phase == ACTIONS_PHASE_RUNNING) {
            phase = "running";
        } else if (status.phase == ACTIONS_PHASE_AWAIT_NEXT) {
            phase = "await-next";
        }
        cJSON_AddStringToObject(playback, "phase", phase);
    } else {
        cJSON_AddNullToObject(root, "playback");
    }
    respond_json(response, 200, root);
}

void http_controller_handle(http_controller_t *controller,
                            const http_controller_request_t *request,
                            http_controller_response_t *response)
{
    response->status_code = 404;
    response->body_length = 0;
    response->body[0] = '\0';

    if (request->method == HTTP_CONTROLLER_PUT &&
        request->body_length > HTTP_CONTROLLER_BODY_LIMIT) {
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "error", "too_large");
        cJSON_AddNumberToObject(root, "maxBytes", HTTP_CONTROLLER_BODY_LIMIT);
        respond_json(response, 413, root);
        return;
    }

    if (request->method == HTTP_CONTROLLER_GET &&
        strcmp(request->path, "/api/v1/status") == 0) {
        handle_status(controller, response);
    } else if (request->method == HTTP_CONTROLLER_GET &&
               strcmp(request->path, "/api/v1/recipes") == 0) {
        handle_get_recipes(controller, response);
    } else if (request->method == HTTP_CONTROLLER_PUT &&
               strcmp(request->path, "/api/v1/recipes") == 0) {
        handle_put_recipes(controller, request, response);
    } else if (request->method == HTTP_CONTROLLER_PUT &&
               strcmp(request->path, "/api/v1/recipes/temporary") == 0) {
        handle_put_temporary(controller, request, response);
    }
}
