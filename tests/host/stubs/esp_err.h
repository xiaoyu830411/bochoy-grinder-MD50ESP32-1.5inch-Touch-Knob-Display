#ifndef TESTS_HOST_STUBS_ESP_ERR_H
#define TESTS_HOST_STUBS_ESP_ERR_H

typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE 0x1104

static inline const char *esp_err_to_name(esp_err_t error)
{
    (void)error;
    return "HOST_ESP_ERROR";
}

#endif
