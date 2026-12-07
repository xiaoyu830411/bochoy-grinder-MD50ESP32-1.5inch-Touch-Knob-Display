#include "nvs_recipe_storage.h"

#include "nvs.h"
#include "esp_log.h"

static const char *const tag = "nvs_recipe_storage";

static recipe_storage_result_t nvs_read(void *context, const char *key,
                                        void *output, size_t capacity,
                                        size_t *actual_size)
{
    nvs_recipe_storage_t *nvs_storage = context;
    nvs_handle_t handle;
    size_t size = 0;
    esp_err_t result;

    esp_err_t open_result = nvs_open(nvs_storage->namespace_name, NVS_READONLY,
                                     &handle);
    if (open_result != ESP_OK) {
        return open_result == ESP_ERR_NVS_NOT_FOUND
            ? RECIPE_STORAGE_NOT_FOUND : RECIPE_STORAGE_ERROR;
    }
    result = nvs_get_blob(handle, key, NULL, &size);
    if (result != ESP_OK) {
        nvs_close(handle);
        return result == ESP_ERR_NVS_NOT_FOUND
            ? RECIPE_STORAGE_NOT_FOUND : RECIPE_STORAGE_ERROR;
    }
    if (size > capacity) {
        nvs_close(handle);
        return RECIPE_STORAGE_ERROR;
    }
    if (nvs_get_blob(handle, key, output, &size) != ESP_OK) {
        nvs_close(handle);
        return RECIPE_STORAGE_ERROR;
    }
    *actual_size = size;
    nvs_close(handle);
    return RECIPE_STORAGE_OK;
}

static recipe_storage_result_t nvs_write(void *context, const char *key,
                                         const void *data, size_t size)
{
    nvs_recipe_storage_t *nvs_storage = context;
    nvs_handle_t handle;

    esp_err_t result = nvs_open(nvs_storage->namespace_name, NVS_READWRITE, &handle);
    nvs_storage->last_error = result;
    if (result != ESP_OK) {
        ESP_LOGE(tag, "NVS open for write failed: %s", esp_err_to_name(result));
        return RECIPE_STORAGE_ERROR;
    }
    result = nvs_set_blob(handle, key, data, size);
    nvs_storage->last_error = result;
    if (result != ESP_OK) {
        ESP_LOGE(tag, "NVS set %s (%u bytes) failed: %s", key, (unsigned)size,
                 esp_err_to_name(result));
        nvs_close(handle);
        return RECIPE_STORAGE_ERROR;
    }
    result = nvs_commit(handle);
    nvs_storage->last_error = result;
    if (result != ESP_OK) {
        ESP_LOGE(tag, "NVS commit %s failed: %s", key, esp_err_to_name(result));
        nvs_close(handle);
        return RECIPE_STORAGE_ERROR;
    }
    nvs_close(handle);
    ESP_LOGI(tag, "NVS write %s: %u bytes", key, (unsigned)size);
    return RECIPE_STORAGE_OK;
}

void nvs_recipe_storage_init(nvs_recipe_storage_t *nvs_storage,
                             const char *namespace_name)
{
    nvs_storage->namespace_name = namespace_name;
    nvs_storage->last_error = ESP_OK;
    nvs_storage->storage = (recipe_storage_t){
        .context = nvs_storage,
        .read = nvs_read,
        .write = nvs_write,
    };
}

recipe_storage_t *nvs_recipe_storage_interface(nvs_recipe_storage_t *nvs_storage)
{
    return &nvs_storage->storage;
}
