#include "diag_periodic.h"

#include "host_test.h"

static void elapsed_interval_emits_once_and_restarts_the_period(void)
{
    uint32_t last_run_ms = 1000;

    HOST_TEST_ASSERT_EQ_INT(0, diag_periodic_due(30999, &last_run_ms, 30000));
    HOST_TEST_ASSERT_EQ_INT(1000, last_run_ms);
    HOST_TEST_ASSERT_EQ_INT(1, diag_periodic_due(31000, &last_run_ms, 30000));
    HOST_TEST_ASSERT_EQ_INT(31000, last_run_ms);
    HOST_TEST_ASSERT_EQ_INT(0, diag_periodic_due(31001, &last_run_ms, 30000));
}

int main(void)
{
    HOST_TEST_RUN(elapsed_interval_emits_once_and_restarts_the_period);
    return host_test_report("diag_periodic");
}
