#ifndef DISPLAY_DMA_H
#define DISPLAY_DMA_H

#include "esp_err.h"
#include "esp_lv_adapter_display.h"

esp_err_t display_dma_init(lv_display_t *disp, esp_lcd_panel_handle_t panel);
void display_dma_log_memory(const char *stage);

#endif
