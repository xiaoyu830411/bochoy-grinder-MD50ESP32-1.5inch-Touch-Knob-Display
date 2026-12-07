#include "input_mapper.h"
#include "host_test.h"
#include "iot_button.h"
#include "iot_knob.h"

static void knob_left_maps_to_forward_rotation(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(input_mapper_knob(KNOB_LEFT, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_ROTATE, input.type);
    HOST_TEST_ASSERT_EQ_INT(1, input.value);
}

static void knob_right_maps_to_reverse_rotation(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(input_mapper_knob(KNOB_RIGHT, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_ROTATE, input.type);
    HOST_TEST_ASSERT_EQ_INT(-1, input.value);
}

static void button_press_down_starts_controller_press_timing(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(input_mapper_button(BUTTON_PRESS_DOWN, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_PRESS_DOWN, input.type);
    HOST_TEST_ASSERT_EQ_INT(0, input.value);
}

static void button_press_up_ends_controller_press_timing(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(input_mapper_button(BUTTON_PRESS_UP, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_PRESS_UP, input.type);
    HOST_TEST_ASSERT_EQ_INT(0, input.value);
}

static void synthetic_button_events_do_not_duplicate_press_handling(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(!input_mapper_button(BUTTON_SINGLE_CLICK, &input));
    HOST_TEST_ASSERT_TRUE(!input_mapper_button(BUTTON_LONG_PRESS_START, &input));
    HOST_TEST_ASSERT_TRUE(!input_mapper_button(BUTTON_LONG_PRESS_HOLD, &input));
    HOST_TEST_ASSERT_TRUE(!input_mapper_button(BUTTON_LONG_PRESS_UP, &input));
}

static void knob_limit_events_do_not_rotate_the_selection(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(!input_mapper_knob(KNOB_H_LIM, &input));
    HOST_TEST_ASSERT_TRUE(!input_mapper_knob(KNOB_L_LIM, &input));
    HOST_TEST_ASSERT_TRUE(!input_mapper_knob(KNOB_ZERO, &input));
}

static void horizontal_swipes_keep_their_metric_navigation_direction(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(input_mapper_swipe(-39, 0, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_SWIPE, input.type);
    HOST_TEST_ASSERT_EQ_INT(1, input.value);
    HOST_TEST_ASSERT_TRUE(input_mapper_swipe(39, 0, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_SWIPE, input.type);
    HOST_TEST_ASSERT_EQ_INT(-1, input.value);
}

static void vertical_swipes_request_step_addition_or_deletion(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(input_mapper_swipe(0, -39, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_ADD_STEP, input.type);
    HOST_TEST_ASSERT_TRUE(input_mapper_swipe(0, 39, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_DELETE_STEP, input.type);
}

static void diagonal_swipes_use_the_dominant_axis(void)
{
    app_input_t input = {0};

    HOST_TEST_ASSERT_TRUE(input_mapper_swipe(-50, 80, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_DELETE_STEP, input.type);
    HOST_TEST_ASSERT_TRUE(input_mapper_swipe(60, -80, &input));
    HOST_TEST_ASSERT_EQ_INT(APP_INPUT_ADD_STEP, input.type);
}

int main(void)
{
    HOST_TEST_RUN(knob_left_maps_to_forward_rotation);
    HOST_TEST_RUN(knob_right_maps_to_reverse_rotation);
    HOST_TEST_RUN(button_press_down_starts_controller_press_timing);
    HOST_TEST_RUN(button_press_up_ends_controller_press_timing);
    HOST_TEST_RUN(synthetic_button_events_do_not_duplicate_press_handling);
    HOST_TEST_RUN(knob_limit_events_do_not_rotate_the_selection);
    HOST_TEST_RUN(horizontal_swipes_keep_their_metric_navigation_direction);
    HOST_TEST_RUN(vertical_swipes_request_step_addition_or_deletion);
    HOST_TEST_RUN(diagonal_swipes_use_the_dominant_axis);
    return host_test_report("input_mapper");
}
