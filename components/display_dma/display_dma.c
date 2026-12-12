#include "display_dma.h"

#include "display_staging.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include <string.h>

#define DISPLAY_DRAW_BUFFER_PIXELS (472u * 20u)

static const char *tag = "display_dma";
static display_staging_t staging;
static lv_disp_draw_buf_t draw_buffer;
static uint8_t staging_storage[DISPLAY_STAGING_CAPACITY] __attribute__((aligned(4)));

void display_dma_log_memory(const char *stage)
{
    const size_t free_bytes = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    const size_t largest_bytes =
        heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    const size_t minimum_bytes =
        heap_caps_get_minimum_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    const size_t internal_free =
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t psram_free =
        heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ESP_LOGI(tag, "%s: free=%u largest=%u minimum=%u",
             stage != NULL ? stage : "unknown", (unsigned)free_bytes,
             (unsigned)largest_bytes, (unsigned)minimum_bytes);
    ESP_LOGI(tag, "%s: internal_free=%u psram_free=%u",
             stage != NULL ? stage : "unknown", (unsigned)internal_free,
             (unsigned)psram_free);
}

static esp_err_t draw_bitmap(lv_display_t *disp, esp_lcd_panel_handle_t panel,
                             int x_start, int y_start, int x_end, int y_end,
                             const void *color_map, void *user_ctx)
{
    (void)disp;
    display_staging_t *target = user_ctx;
    const display_staging_result_t copy_result = display_staging_copy(
        target, x_start, y_start, x_end, y_end, color_map);
    if (copy_result != DISPLAY_STAGING_OK) {
        ESP_LOGE(tag, "Display staging rejected flush: %d", (int)copy_result);
        display_dma_log_memory("display_draw_failed");
        return copy_result == DISPLAY_STAGING_TOO_LARGE ? ESP_ERR_INVALID_SIZE
                                                        : ESP_ERR_INVALID_ARG;
    }

    const esp_err_t result = esp_lcd_panel_draw_bitmap(
        panel, x_start, y_start, x_end, y_end, target->pixels);
    if (result != ESP_OK) {
        ESP_LOGE(tag, "Display draw failed: %s", esp_err_to_name(result));
        display_dma_log_memory("display_draw_failed");
    }
    return result;
}

esp_err_t display_dma_init(lv_display_t *disp, esp_lcd_panel_handle_t panel)
{
    if (disp == NULL || panel == NULL || disp->driver == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const display_staging_result_t staging_result = display_staging_init(
        &staging, staging_storage, DISPLAY_STAGING_CAPACITY);
    if (staging_result != DISPLAY_STAGING_OK) {
        memset(&staging, 0, sizeof(staging));
        return ESP_ERR_INVALID_STATE;
    }
    void *draw_pixels = heap_caps_malloc(DISPLAY_DRAW_BUFFER_PIXELS * 2u,
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (draw_pixels == NULL) {
        memset(&staging, 0, sizeof(staging));
        display_dma_log_memory("display_draw_buffer_alloc_failed");
        return ESP_ERR_NO_MEM;
    }
    lv_disp_draw_buf_t *previous_draw_buffer = disp->driver->draw_buf;
    lv_disp_draw_buf_init(&draw_buffer, draw_pixels, NULL,
                          DISPLAY_DRAW_BUFFER_PIXELS);
    disp->driver->draw_buf = &draw_buffer;
    const esp_lv_adapter_draw_bitmap_callbacks_t callbacks = {
        .custom_draw_bitmap = draw_bitmap,
    };
    const esp_err_t result = esp_lv_adapter_set_draw_bitmap_callbacks(
        disp, &callbacks, &staging);
    if (result != ESP_OK) {
        disp->driver->draw_buf = previous_draw_buffer;
        heap_caps_free(draw_pixels);
        memset(&staging, 0, sizeof(staging));
    }
    return result;
}
