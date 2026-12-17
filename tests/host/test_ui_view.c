#include "host_test.h"
#include "lvgl_test_double.h"
#include "ui_fonts.h"
#include "ui_icons.h"
#include "ui_view.h"

#define TEST_FONT(name) const lv_font_t name = {0}
TEST_FONT(ui_font_cjk_12);
TEST_FONT(ui_font_cjk_14);
TEST_FONT(ui_font_cjk_15);
TEST_FONT(ui_font_cjk_15_medium);
TEST_FONT(ui_font_cjk_18);
TEST_FONT(ui_font_cjk_20);
TEST_FONT(ui_font_cjk_26_medium);
TEST_FONT(ui_font_cjk_30_medium);
TEST_FONT(ui_font_cjk_33_medium);
TEST_FONT(ui_font_cjk_42_medium);
TEST_FONT(ui_font_mono_13);
TEST_FONT(ui_font_mono_14);
TEST_FONT(ui_font_mono_16);
TEST_FONT(ui_font_mono_61);
TEST_FONT(ui_font_mono_77);
TEST_FONT(ui_font_mono_79);
TEST_FONT(ui_font_mono_89);

#define TEST_ICON(name) const lv_img_dsc_t name = {.header = {.w = 1, .h = 1}}
TEST_ICON(ui_icon_bluetooth_15);
TEST_ICON(ui_icon_bluetooth_28);
TEST_ICON(ui_icon_bluetooth_off_15);
TEST_ICON(ui_icon_check_10);
TEST_ICON(ui_icon_check_11);
TEST_ICON(ui_icon_check_15);
TEST_ICON(ui_icon_check_22);
TEST_ICON(ui_icon_check_24);
TEST_ICON(ui_icon_chevron_right_14);
TEST_ICON(ui_icon_circle_alert_48);
TEST_ICON(ui_icon_gauge_28);
TEST_ICON(ui_icon_loader_circle_35);
TEST_ICON(ui_icon_loader_circle_36);
TEST_ICON(ui_icon_rotate_ccw_28);
TEST_ICON(ui_icon_settings_54);
TEST_ICON(ui_icon_shield_alert_28);
TEST_ICON(ui_icon_wifi_28);

static ui_view_data_t numeric_edit_data(void)
{
    ui_view_data_t data = {0};
    data.screen = UI_SCREEN_EDIT;
    data.tone = UI_TONE_AMBER;
    data.editing_value = true;
    data.edit_value_visible = true;
    data.metric_tab_count = 5;
    snprintf(data.title, sizeof(data.title), "%s", "Recipe");
    snprintf(data.grind_value, sizeof(data.grind_value), "%s", "420");
    snprintf(data.motor_value, sizeof(data.motor_value), "%s", "260");
    snprintf(data.feed_value, sizeof(data.feed_value), "%s", "8");
    data.has_reference_dose = true;
    snprintf(data.reference_dose_value, sizeof(data.reference_dose_value), "%s", "6.0");
    snprintf(data.parameter_text, sizeof(data.parameter_text), "%s",
             "Motor 260 | Feed 8 | Weight 6.0");
    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "420");
    return data;
}

static void initial_numeric_edit_view_builds_once_and_exposes_the_number(void)
{
    ui_view_t view;
    ui_view_data_t data = numeric_edit_data();

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);

    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_79);
    HOST_TEST_ASSERT_EQ_INT(1, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_TRUE(number != NULL);
    HOST_TEST_ASSERT_STREQ("420", lv_label_get_text(number));
}

static void numeric_value_changes_update_the_existing_label_without_rebuilding(void)
{
    ui_view_t view;
    ui_view_data_t data = numeric_edit_data();

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);
    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_79);

    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "430");
    ui_view_render(&view, &data, 20);

    HOST_TEST_ASSERT_EQ_INT(1, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_TRUE(number == lvgl_test_find_active_label_by_font(&ui_font_mono_79));
    HOST_TEST_ASSERT_STREQ("430", lv_label_get_text(number));
}

static void linked_grind_value_changes_do_not_rebuild_the_numeric_edit_view(void)
{
    ui_view_t view;
    ui_view_data_t data = numeric_edit_data();

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);
    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_79);

    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "430");
    snprintf(data.grind_value, sizeof(data.grind_value), "%s", "430");
    ui_view_render(&view, &data, 20);

    HOST_TEST_ASSERT_EQ_INT(1, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_TRUE(number == lvgl_test_find_active_label_by_font(&ui_font_mono_79));
    HOST_TEST_ASSERT_STREQ("430", lv_label_get_text(number));
}

static void linked_motor_value_changes_do_not_rebuild_the_numeric_edit_view(void)
{
    ui_view_t view;
    ui_view_data_t data = numeric_edit_data();
    data.metric_index = 1;
    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "260");

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);
    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_79);

    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "270");
    snprintf(data.motor_value, sizeof(data.motor_value), "%s", "270");
    snprintf(data.parameter_text, sizeof(data.parameter_text), "%s",
             "Motor 270 | Feed 8 | Weight 6.0");
    ui_view_render(&view, &data, 20);

    HOST_TEST_ASSERT_EQ_INT(1, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_TRUE(number == lvgl_test_find_active_label_by_font(&ui_font_mono_79));
    HOST_TEST_ASSERT_STREQ("270", lv_label_get_text(number));
}

static void linked_feed_value_changes_do_not_rebuild_the_numeric_edit_view(void)
{
    ui_view_t view;
    ui_view_data_t data = numeric_edit_data();
    data.metric_index = 2;
    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "8");

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);
    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_79);

    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "9");
    snprintf(data.feed_value, sizeof(data.feed_value), "%s", "9");
    snprintf(data.parameter_text, sizeof(data.parameter_text), "%s",
             "Motor 260 | Feed 9 | Weight 6.0");
    ui_view_render(&view, &data, 20);

    HOST_TEST_ASSERT_EQ_INT(1, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_TRUE(number == lvgl_test_find_active_label_by_font(&ui_font_mono_79));
    HOST_TEST_ASSERT_STREQ("9", lv_label_get_text(number));
}

static void linked_reference_dose_changes_do_not_rebuild_the_numeric_edit_view(void)
{
    ui_view_t view;
    ui_view_data_t data = numeric_edit_data();
    data.metric_index = 3;
    data.has_reference_dose = false;
    snprintf(data.reference_dose_value, sizeof(data.reference_dose_value), "%s", "0.0");
    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "0");
    snprintf(data.parameter_text, sizeof(data.parameter_text), "%s",
             "Motor 260 | Feed 8");

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);
    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_79);

    data.has_reference_dose = true;
    snprintf(data.reference_dose_value, sizeof(data.reference_dose_value), "%s", "0.1");
    snprintf(data.metric_value, sizeof(data.metric_value), "%s", "0.1");
    snprintf(data.parameter_text, sizeof(data.parameter_text), "%s",
             "Motor 260 | Feed 8 | Weight 0.1");
    ui_view_render(&view, &data, 20);

    HOST_TEST_ASSERT_EQ_INT(1, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_TRUE(number == lvgl_test_find_active_label_by_font(&ui_font_mono_79));
    HOST_TEST_ASSERT_STREQ("0.1", lv_label_get_text(number));
}

static void waiting_page_linked_value_changes_still_rebuild_the_view(void)
{
    ui_view_t view;
    ui_view_data_t data = {0};
    data.screen = UI_SCREEN_WAITING;
    data.tone = UI_TONE_GREEN;
    snprintf(data.grind_value, sizeof(data.grind_value), "%s", "420");
    snprintf(data.parameter_text, sizeof(data.parameter_text), "%s",
             "Motor 260 | Feed 8");

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);

    snprintf(data.grind_value, sizeof(data.grind_value), "%s", "430");
    snprintf(data.parameter_text, sizeof(data.parameter_text), "%s",
             "Motor 270 | Feed 8");
    ui_view_render(&view, &data, 20);

    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_61);
    HOST_TEST_ASSERT_EQ_INT(2, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_STREQ("430", lv_label_get_text(number));
}

static void numeric_visibility_changes_update_the_existing_label_without_rebuilding(void)
{
    ui_view_t view;
    ui_view_data_t data = numeric_edit_data();

    lvgl_test_reset();
    ui_view_init(&view, NULL, NULL);
    ui_view_render(&view, &data, 0);
    lv_obj_t *number = lvgl_test_find_active_label_by_font(&ui_font_mono_79);

    data.edit_value_visible = false;
    ui_view_render(&view, &data, 500);

    HOST_TEST_ASSERT_EQ_INT(1, lvgl_test_screen_clean_count());
    HOST_TEST_ASSERT_TRUE(number == lvgl_test_find_active_label_by_font(&ui_font_mono_79));
    HOST_TEST_ASSERT_STREQ("", lv_label_get_text(number));
}

int main(void)
{
    HOST_TEST_RUN(initial_numeric_edit_view_builds_once_and_exposes_the_number);
    HOST_TEST_RUN(numeric_value_changes_update_the_existing_label_without_rebuilding);
    HOST_TEST_RUN(linked_grind_value_changes_do_not_rebuild_the_numeric_edit_view);
    HOST_TEST_RUN(linked_motor_value_changes_do_not_rebuild_the_numeric_edit_view);
    HOST_TEST_RUN(linked_feed_value_changes_do_not_rebuild_the_numeric_edit_view);
    HOST_TEST_RUN(linked_reference_dose_changes_do_not_rebuild_the_numeric_edit_view);
    HOST_TEST_RUN(waiting_page_linked_value_changes_still_rebuild_the_view);
    HOST_TEST_RUN(numeric_visibility_changes_update_the_existing_label_without_rebuilding);
    return host_test_report("ui_view");
}
