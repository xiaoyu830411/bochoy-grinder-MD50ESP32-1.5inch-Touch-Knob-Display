#ifndef WIFI_CREDENTIALS_H
#define WIFI_CREDENTIALS_H

#include "recipe_store.h"

#define WIFI_SSID_CAPACITY 33
#define WIFI_PASSWORD_CAPACITY 65

typedef struct {
    char ssid[WIFI_SSID_CAPACITY];
    char password[WIFI_PASSWORD_CAPACITY];
} wifi_credentials_t;

typedef enum {
    WIFI_CREDENTIALS_OK = 0,
    WIFI_CREDENTIALS_INVALID,
    WIFI_CREDENTIALS_STORAGE_ERROR
} wifi_credentials_result_t;

typedef struct {
    recipe_storage_t storage;
    wifi_credentials_t credentials;
    bool has_credentials;
} wifi_credentials_store_t;

bool wifi_credentials_valid(const wifi_credentials_t *credentials);
wifi_credentials_result_t wifi_credentials_store_init(
    wifi_credentials_store_t *store, const recipe_storage_t *storage);
bool wifi_credentials_store_has(const wifi_credentials_store_t *store);
const wifi_credentials_t *wifi_credentials_store_get(
    const wifi_credentials_store_t *store);
wifi_credentials_result_t wifi_credentials_store_save(
    wifi_credentials_store_t *store, const wifi_credentials_t *credentials);

#endif
