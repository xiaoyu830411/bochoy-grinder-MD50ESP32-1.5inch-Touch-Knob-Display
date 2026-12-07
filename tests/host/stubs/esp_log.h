#ifndef TESTS_HOST_STUBS_ESP_LOG_H
#define TESTS_HOST_STUBS_ESP_LOG_H

static inline void host_esp_log(const char *tag, const char *format, ...)
{
    (void)tag;
    (void)format;
}

#define ESP_LOGE(tag, ...) host_esp_log(tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) host_esp_log(tag, __VA_ARGS__)

#endif
