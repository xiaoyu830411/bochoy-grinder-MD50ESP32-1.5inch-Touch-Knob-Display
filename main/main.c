#include "app_runtime.h"
#include "bsp_knob_15_md50et.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "input_mapper.h"
#include "nimble_transport.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "nvs_recipe_storage.h"
#include "ui_view.h"

#include <stdint.h>

#define INPUT_QUEUE_LENGTH 32
#define FRAME_DELAY_MS 20

#ifdef CONFIG_APP_USE_DEMO_DEVICE
static const char *tag = "bochoy_demo";
#else
static const char *tag = "bochoy_gateway";
static nimble_transport_t ble_transport;
#endif
static app_runtime_t *runtime;
static nvs_recipe_storage_t storage;
static ui_view_t *view;
static QueueHandle_t input_queue;

extern const char zh_txt_start[] asm("_binary_zh_txt_start");
extern const char en_txt_start[] asm("_binary_en_txt_start");

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

static void stop_after_error(const char *message, esp_err_t error)
{
    ESP_LOGE(tag, "%s: %s", message, esp_err_to_name(error));
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

static void log_nvs_diagnostics(void)
{
    nvs_stats_t stats;
    esp_err_t result = nvs_get_stats(NULL, &stats);
    if (result == ESP_OK) {
        ESP_LOGE(tag, "NVS stats: used=%u free=%u total=%u namespaces=%u",
                 (unsigned)stats.used_entries, (unsigned)stats.free_entries,
                 (unsigned)stats.total_entries, (unsigned)stats.namespace_count);
    } else {
        ESP_LOGE(tag, "NVS stats failed: %s", esp_err_to_name(result));
    }

    nvs_handle_t handle;
    result = nvs_open("bochoy", NVS_READONLY, &handle);
    if (result != ESP_OK) {
        ESP_LOGE(tag, "NVS namespace open failed: %s", esp_err_to_name(result));
        return;
    }
    static const char *const keys[] = {
        "persistent", "free", "selection", "settings.lang", "settings.grndr"
    };
    for (size_t index = 0; index < sizeof(keys) / sizeof(keys[0]); ++index) {
        size_t size = 0;
        result = nvs_get_blob(handle, keys[index], NULL, &size);
        ESP_LOGE(tag, "NVS key %s: %s, size=%u", keys[index],
                 esp_err_to_name(result), (unsigned)size);
    }
    nvs_close(handle);
}

static void queue_input(const app_input_t *input, void *context)
{
    (void)context;
    if (xQueueSend(input_queue, input, 0) != pdPASS) {
        ESP_LOGW(tag, "Input queue full; event dropped");
    }
}

static void knob_event(void *event_pointer)
{
    app_input_t input;
    if (input_mapper_knob((int)(intptr_t)event_pointer, &input)) {
        queue_input(&input, NULL);
    }
}

static void button_event(void *event_pointer)
{
    app_input_t input;
    if (input_mapper_button((int)(intptr_t)event_pointer, &input)) {
        queue_input(&input, NULL);
    }
}

void app_main(void)
{
    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) {
        stop_after_error("NVS initialization failed; flash was not erased", result);
    }
    input_queue = xQueueCreate(INPUT_QUEUE_LENGTH, sizeof(app_input_t));
    if (input_queue == NULL) {
        stop_after_error("Input queue creation failed", ESP_ERR_NO_MEM);
    }

    nvs_recipe_storage_init(&storage, "bochoy");
    runtime = heap_caps_calloc(1, sizeof(*runtime), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    view = heap_caps_calloc(1, sizeof(*view), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (runtime == NULL || view == NULL) {
        stop_after_error("PSRAM allocation failed", ESP_ERR_NO_MEM);
    }
    bool initialized;
#ifdef CONFIG_APP_USE_DEMO_DEVICE
    const grinder_snapshot_t initial_snapshot = {
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .current_grind_valid = true,
        .current_grind = 680,
        .target_grind_valid = true,
        .target_grind = 680,
        .motor_valid = true,
        .motor = 800,
        .feed_valid = true,
        .feed = 20,
    };
    initialized = app_runtime_init(runtime, nvs_recipe_storage_interface(&storage),
                                   &initial_snapshot, zh_txt_start, en_txt_start);
#else
    result = nimble_transport_init(&ble_transport);
    if (result != ESP_OK) {
        stop_after_error("NimBLE initialization failed", result);
    }
    const grinder_transport_t transport = nimble_transport_interface(&ble_transport);
    initialized = app_runtime_init_crystal(
        runtime, nvs_recipe_storage_interface(&storage), &transport,
        zh_txt_start, en_txt_start);
    if (initialized) {
        nimble_transport_bind(&ble_transport, &runtime->session,
                              &runtime->crystal);
    }
#endif
    if (!initialized) {
        log_nvs_diagnostics();
        stop_after_error("Application data initialization failed", ESP_FAIL);
    }

    bsp_knob_15_md50et_handles_t handles = {0};
    result = bsp_knob_15_md50et_init(&handles);
    if (result != ESP_OK) {
        stop_after_error("BSP initialization failed", result);
    }
    ui_view_init(view, queue_input, NULL);
    bsp_knob_15_md50et_register_knob_cb(knob_event);
    bsp_knob_15_md50et_register_button_cb(button_event);
    bsp_knob_15_md50et_backlight_on();

    for (;;) {
        app_input_t input;
        while (xQueueReceive(input_queue, &input, 0) == pdPASS) {
            app_runtime_handle_input(runtime, &input, now_ms());
        }
#ifndef CONFIG_APP_USE_DEMO_DEVICE
        nimble_transport_process(&ble_transport, now_ms());
#endif
        app_runtime_tick(runtime, now_ms());
        if (bsp_knob_15_md50et_lock(-1) == ESP_OK) {
            ui_view_render(view, app_runtime_view_data(runtime), now_ms());
            bsp_knob_15_md50et_unlock();
        } else {
            ESP_LOGW(tag, "LVGL lock failed");
        }
        vTaskDelay(pdMS_TO_TICKS(FRAME_DELAY_MS));
    }
}
