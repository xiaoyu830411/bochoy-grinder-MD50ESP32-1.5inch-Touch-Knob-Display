#include "rotation_acceleration.h"

#include "host_test.h"

static void first_rotation_uses_one_times_multiplier(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);

    HOST_TEST_ASSERT_EQ_INT(1, rotation_acceleration_multiplier(
        &acceleration, 1, 1000));
}

static void intervals_over_200ms_use_one_times_multiplier(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);

    HOST_TEST_ASSERT_EQ_INT(1, rotation_acceleration_multiplier(
        &acceleration, 1, 1201));
}

static void intervals_up_to_200ms_use_two_times_multiplier(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);

    HOST_TEST_ASSERT_EQ_INT(2, rotation_acceleration_multiplier(
        &acceleration, 1, 1150));
}

static void intervals_up_to_100ms_use_five_times_multiplier(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);

    HOST_TEST_ASSERT_EQ_INT(5, rotation_acceleration_multiplier(
        &acceleration, 1, 1080));
}

static void positive_intervals_up_to_50ms_use_ten_times_multiplier(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);

    HOST_TEST_ASSERT_EQ_INT(10, rotation_acceleration_multiplier(
        &acceleration, 1, 1050));
}

static void reversing_direction_resets_the_current_step_to_one_times(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1040);

    HOST_TEST_ASSERT_EQ_INT(1, rotation_acceleration_multiplier(
        &acceleration, -1, 1080));
}

static void a_long_pause_returns_directly_from_ten_times_to_one_time(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1040);

    HOST_TEST_ASSERT_EQ_INT(1, rotation_acceleration_multiplier(
        &acceleration, 1, 1241));
}

static void zero_interval_keeps_the_current_multiplier(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1040);

    HOST_TEST_ASSERT_EQ_INT(10, rotation_acceleration_multiplier(
        &acceleration, 1, 1040));
}

static void a_zero_timestamp_is_valid_previous_event_history(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 0);

    HOST_TEST_ASSERT_EQ_INT(2, rotation_acceleration_multiplier(
        &acceleration, 1, 150));
}

static void timestamp_wraparound_uses_unsigned_elapsed_time(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, UINT32_MAX - 100);

    HOST_TEST_ASSERT_EQ_INT(2, rotation_acceleration_multiplier(
        &acceleration, 1, 50));
}

static void reset_makes_the_next_rotation_a_single_speed_first_step(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1040);
    rotation_acceleration_reset(&acceleration);

    HOST_TEST_ASSERT_EQ_INT(1, rotation_acceleration_multiplier(
        &acceleration, 1, 1060));
}

static void exactly_100ms_remains_in_the_five_times_band(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);

    HOST_TEST_ASSERT_EQ_INT(5, rotation_acceleration_multiplier(
        &acceleration, 1, 1100));
}

static void exactly_200ms_remains_in_the_two_times_band(void)
{
    rotation_acceleration_t acceleration;
    rotation_acceleration_reset(&acceleration);
    (void)rotation_acceleration_multiplier(&acceleration, 1, 1000);

    HOST_TEST_ASSERT_EQ_INT(2, rotation_acceleration_multiplier(
        &acceleration, 1, 1200));
}

int main(void)
{
    HOST_TEST_RUN(first_rotation_uses_one_times_multiplier);
    HOST_TEST_RUN(intervals_over_200ms_use_one_times_multiplier);
    HOST_TEST_RUN(intervals_up_to_200ms_use_two_times_multiplier);
    HOST_TEST_RUN(intervals_up_to_100ms_use_five_times_multiplier);
    HOST_TEST_RUN(positive_intervals_up_to_50ms_use_ten_times_multiplier);
    HOST_TEST_RUN(reversing_direction_resets_the_current_step_to_one_times);
    HOST_TEST_RUN(a_long_pause_returns_directly_from_ten_times_to_one_time);
    HOST_TEST_RUN(zero_interval_keeps_the_current_multiplier);
    HOST_TEST_RUN(a_zero_timestamp_is_valid_previous_event_history);
    HOST_TEST_RUN(timestamp_wraparound_uses_unsigned_elapsed_time);
    HOST_TEST_RUN(reset_makes_the_next_rotation_a_single_speed_first_step);
    HOST_TEST_RUN(exactly_100ms_remains_in_the_five_times_band);
    HOST_TEST_RUN(exactly_200ms_remains_in_the_two_times_band);
    return host_test_report("rotation_acceleration");
}
