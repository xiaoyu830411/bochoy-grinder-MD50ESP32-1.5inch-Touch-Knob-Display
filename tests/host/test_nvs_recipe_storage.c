#include "nvs_recipe_storage.h"
#include "host_test.h"
#include "nvs.h"

#include <stdio.h>
#include <string.h>

static struct {
    esp_err_t open_result;
    esp_err_t size_result;
    esp_err_t data_result;
    esp_err_t set_result;
    esp_err_t commit_result;
    uint8_t data[32];
    size_t size;
    nvs_open_mode_t open_mode;
    unsigned open_calls;
    unsigned set_calls;
    unsigned commit_calls;
    unsigned close_calls;
    char key[24];
} mock_nvs;

static void reset_mock(void)
{
    memset(&mock_nvs, 0, sizeof(mock_nvs));
}

esp_err_t nvs_open(const char *namespace_name, nvs_open_mode_t open_mode,
                   nvs_handle_t *out_handle)
{
    (void)namespace_name;
    ++mock_nvs.open_calls;
    mock_nvs.open_mode = open_mode;
    *out_handle = 42;
    return mock_nvs.open_result;
}

esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *out_value,
                       size_t *length)
{
    (void)handle;
    snprintf(mock_nvs.key, sizeof(mock_nvs.key), "%s", key);
    if (out_value == NULL) {
        *length = mock_nvs.size;
        return mock_nvs.size_result;
    }
    if (*length < mock_nvs.size) {
        return ESP_FAIL;
    }
    memcpy(out_value, mock_nvs.data, mock_nvs.size);
    *length = mock_nvs.size;
    return mock_nvs.data_result;
}

esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key,
                       const void *value, size_t length)
{
    (void)handle;
    ++mock_nvs.set_calls;
    snprintf(mock_nvs.key, sizeof(mock_nvs.key), "%s", key);
    memcpy(mock_nvs.data, value, length);
    mock_nvs.size = length;
    return mock_nvs.set_result;
}

esp_err_t nvs_commit(nvs_handle_t handle)
{
    (void)handle;
    ++mock_nvs.commit_calls;
    return mock_nvs.commit_result;
}

void nvs_close(nvs_handle_t handle)
{
    (void)handle;
    ++mock_nvs.close_calls;
}

static void nvs_read_returns_the_blob_and_closes_the_handle(void)
{
    nvs_recipe_storage_t adapter;
    uint8_t output[8] = {0};
    size_t actual_size = 0;
    reset_mock();
    mock_nvs.size = 4;
    memcpy(mock_nvs.data, "\x01\x02\x03\x04", 4);
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_OK,
        storage->read(storage->context, "persistent", output, sizeof(output),
                      &actual_size));
    HOST_TEST_ASSERT_EQ_INT(4, actual_size);
    HOST_TEST_ASSERT_EQ_INT(0, memcmp(output, "\x01\x02\x03\x04", 4));
    HOST_TEST_ASSERT_EQ_INT(NVS_READONLY, mock_nvs.open_mode);
    HOST_TEST_ASSERT_STREQ("persistent", mock_nvs.key);
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.close_calls);
}

static void nvs_read_maps_missing_blob_to_not_found(void)
{
    nvs_recipe_storage_t adapter;
    uint8_t output[8] = {0};
    size_t actual_size = 0;
    reset_mock();
    mock_nvs.size_result = ESP_ERR_NVS_NOT_FOUND;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_NOT_FOUND,
        storage->read(storage->context, "free", output, sizeof(output),
                      &actual_size));
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.close_calls);
}

static void nvs_read_maps_missing_namespace_to_not_found(void)
{
    nvs_recipe_storage_t adapter;
    uint8_t output[8] = {0};
    size_t actual_size = 0;
    reset_mock();
    mock_nvs.open_result = ESP_ERR_NVS_NOT_FOUND;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_NOT_FOUND,
        storage->read(storage->context, "persistent", output, sizeof(output),
                      &actual_size));
}

static void nvs_write_sets_commits_and_closes_the_handle(void)
{
    nvs_recipe_storage_t adapter;
    reset_mock();
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_OK,
        storage->write(storage->context, "persistent", "\x01\x02\x03\x04", 4));
    HOST_TEST_ASSERT_EQ_INT(NVS_READWRITE, mock_nvs.open_mode);
    HOST_TEST_ASSERT_STREQ("persistent", mock_nvs.key);
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.set_calls);
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.commit_calls);
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.close_calls);
    HOST_TEST_ASSERT_EQ_INT(4, mock_nvs.size);
    HOST_TEST_ASSERT_EQ_INT(0, memcmp(mock_nvs.data, "\x01\x02\x03\x04", 4));
}

static void nvs_read_rejects_a_blob_larger_than_the_output_capacity(void)
{
    nvs_recipe_storage_t adapter;
    uint8_t output[4] = {0};
    size_t actual_size = 0;
    reset_mock();
    mock_nvs.size = 5;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_ERROR,
        storage->read(storage->context, "persistent", output, sizeof(output),
                      &actual_size));
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.close_calls);
}

static void nvs_read_returns_an_error_when_reading_the_data_fails(void)
{
    nvs_recipe_storage_t adapter;
    uint8_t output[4] = {0};
    size_t actual_size = 0;
    reset_mock();
    mock_nvs.size = 4;
    mock_nvs.data_result = ESP_FAIL;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_ERROR,
        storage->read(storage->context, "persistent", output, sizeof(output),
                      &actual_size));
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.close_calls);
}

static void nvs_read_returns_an_error_when_open_fails(void)
{
    nvs_recipe_storage_t adapter;
    uint8_t output[4] = {0};
    size_t actual_size = 0;
    reset_mock();
    mock_nvs.open_result = ESP_FAIL;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_ERROR,
        storage->read(storage->context, "persistent", output, sizeof(output),
                      &actual_size));
    HOST_TEST_ASSERT_EQ_INT(0, mock_nvs.close_calls);
}

static void nvs_write_does_not_commit_when_set_fails(void)
{
    nvs_recipe_storage_t adapter;
    reset_mock();
    mock_nvs.set_result = ESP_FAIL;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_ERROR,
        storage->write(storage->context, "persistent", "\x01", 1));
    HOST_TEST_ASSERT_EQ_INT(0, mock_nvs.commit_calls);
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.close_calls);
}

static void nvs_write_preserves_the_underlying_space_error_for_diagnostics(void)
{
    nvs_recipe_storage_t adapter;
    reset_mock();
    mock_nvs.set_result = ESP_ERR_NVS_NOT_ENOUGH_SPACE;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_ERROR,
        storage->write(storage->context, "persistent", "\x01", 1));
    HOST_TEST_ASSERT_EQ_INT(ESP_ERR_NVS_NOT_ENOUGH_SPACE, adapter.last_error);
    HOST_TEST_ASSERT_EQ_INT(0, mock_nvs.commit_calls);
}

static void nvs_write_returns_an_error_and_closes_when_commit_fails(void)
{
    nvs_recipe_storage_t adapter;
    reset_mock();
    mock_nvs.commit_result = ESP_FAIL;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_ERROR,
        storage->write(storage->context, "persistent", "\x01", 1));
    HOST_TEST_ASSERT_EQ_INT(ESP_FAIL, adapter.last_error);
    HOST_TEST_ASSERT_EQ_INT(1, mock_nvs.close_calls);
}

static void nvs_write_does_not_touch_the_blob_when_open_fails(void)
{
    nvs_recipe_storage_t adapter;
    reset_mock();
    mock_nvs.open_result = ESP_FAIL;
    nvs_recipe_storage_init(&adapter, "bochoy");
    recipe_storage_t *storage = nvs_recipe_storage_interface(&adapter);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORAGE_ERROR,
        storage->write(storage->context, "persistent", "\x01", 1));
    HOST_TEST_ASSERT_EQ_INT(ESP_FAIL, adapter.last_error);
    HOST_TEST_ASSERT_EQ_INT(0, mock_nvs.set_calls);
    HOST_TEST_ASSERT_EQ_INT(0, mock_nvs.commit_calls);
    HOST_TEST_ASSERT_EQ_INT(0, mock_nvs.close_calls);
}

int main(void)
{
    HOST_TEST_RUN(nvs_read_returns_the_blob_and_closes_the_handle);
    HOST_TEST_RUN(nvs_read_maps_missing_blob_to_not_found);
    HOST_TEST_RUN(nvs_read_maps_missing_namespace_to_not_found);
    HOST_TEST_RUN(nvs_write_sets_commits_and_closes_the_handle);
    HOST_TEST_RUN(nvs_read_rejects_a_blob_larger_than_the_output_capacity);
    HOST_TEST_RUN(nvs_read_returns_an_error_when_reading_the_data_fails);
    HOST_TEST_RUN(nvs_read_returns_an_error_when_open_fails);
    HOST_TEST_RUN(nvs_write_does_not_commit_when_set_fails);
    HOST_TEST_RUN(nvs_write_preserves_the_underlying_space_error_for_diagnostics);
    HOST_TEST_RUN(nvs_write_returns_an_error_and_closes_when_commit_fails);
    HOST_TEST_RUN(nvs_write_does_not_touch_the_blob_when_open_fails);
    return host_test_report("nvs_recipe_storage");
}
