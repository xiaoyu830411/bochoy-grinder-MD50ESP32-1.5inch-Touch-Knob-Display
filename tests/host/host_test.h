#ifndef HOST_TEST_H
#define HOST_TEST_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int host_test_assertions;
static int host_test_failures;
static const char *host_test_current_case;

#define HOST_TEST_RUN(test_case)                   \
    do {                                           \
        host_test_current_case = #test_case;        \
        test_case();                               \
    } while (0)

#define HOST_TEST_ASSERT_TRUE(condition)                              \
    do {                                                              \
        ++host_test_assertions;                                       \
        if (!(condition)) {                                           \
            ++host_test_failures;                                     \
            printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__,       \
                   host_test_current_case, #condition);                \
        }                                                             \
    } while (0)

#define HOST_TEST_ASSERT_EQ_INT(expected, actual)                              \
    do {                                                                       \
        const long host_test_expected = (long)(expected);                       \
        const long host_test_actual = (long)(actual);                           \
        ++host_test_assertions;                                                \
        if (host_test_expected != host_test_actual) {                           \
            ++host_test_failures;                                              \
            printf("FAIL %s:%d: %s: expected %ld, got %ld\n", __FILE__,       \
                   __LINE__, host_test_current_case, host_test_expected,       \
                   host_test_actual);                                          \
        }                                                                      \
    } while (0)

#define HOST_TEST_ASSERT_BYTES(expected, actual, length)                       \
    do {                                                                       \
        ++host_test_assertions;                                                \
        if (memcmp((expected), (actual), (length)) != 0) {                     \
            ++host_test_failures;                                              \
            printf("FAIL %s:%d: %s: byte arrays differ\n", __FILE__,          \
                   __LINE__, host_test_current_case);                          \
        }                                                                      \
    } while (0)

#define HOST_TEST_ASSERT_STREQ(expected, actual)                               \
    do {                                                                       \
        const char *host_test_expected_string = (expected);                     \
        const char *host_test_actual_string = (actual);                         \
        ++host_test_assertions;                                                \
        if (host_test_actual_string == NULL ||                                 \
            strcmp(host_test_expected_string, host_test_actual_string) != 0) {  \
            ++host_test_failures;                                              \
            printf("FAIL %s:%d: %s: expected \"%s\", got \"%s\"\n",           \
                   __FILE__, __LINE__, host_test_current_case,                 \
                   host_test_expected_string,                                  \
                   host_test_actual_string == NULL ? "(null)"                  \
                                                   : host_test_actual_string); \
        }                                                                      \
    } while (0)

static inline int host_test_report(const char *suite)
{
    if (host_test_failures == 0) {
        printf("PASS %s: %d assertions\n", suite, host_test_assertions);
        return 0;
    }

    printf("FAIL %s: %d of %d assertions failed\n", suite,
           host_test_failures, host_test_assertions);
    return 1;
}

#endif
