#ifndef TESTS_HOST_STUBS_LVGL_TEST_DOUBLE_H
#define TESTS_HOST_STUBS_LVGL_TEST_DOUBLE_H

#include "lvgl.h"

void lvgl_test_reset(void);
int lvgl_test_screen_clean_count(void);
lv_obj_t *lvgl_test_find_active_label_by_font(const lv_font_t *font);

#endif
