#ifndef NVS_RECIPE_STORAGE_H
#define NVS_RECIPE_STORAGE_H

#include "recipe_store.h"
#include "esp_err.h"

typedef struct {
    const char *namespace_name;
    esp_err_t last_error;
    recipe_storage_t storage;
} nvs_recipe_storage_t;

void nvs_recipe_storage_init(nvs_recipe_storage_t *nvs_storage,
                             const char *namespace_name);
recipe_storage_t *nvs_recipe_storage_interface(nvs_recipe_storage_t *nvs_storage);

#endif
