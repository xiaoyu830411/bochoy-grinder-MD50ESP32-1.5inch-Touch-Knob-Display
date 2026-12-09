#include "display_staging.h"

#include "host_test.h"

#include <limits.h>
#include <string.h>

static uint8_t staging_memory[DISPLAY_STAGING_CAPACITY + 2];
static uint8_t source_pixels[DISPLAY_STAGING_CAPACITY];

static void full_twenty_line_flush_copies_exactly_18880_bytes(void)
{
    for (size_t i = 0; i < sizeof(source_pixels); ++i) {
        source_pixels[i] = (uint8_t)(i * 37u);
    }
    memset(staging_memory, 0xa5, sizeof(staging_memory));
    display_staging_t staging;
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_OK,
                            display_staging_init(&staging, staging_memory,
                                                 DISPLAY_STAGING_CAPACITY));

    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_OK,
                            display_staging_copy(&staging, 0, 0, 472, 20,
                                                 source_pixels));
    HOST_TEST_ASSERT_EQ_INT(18880, staging.flush_size);
    HOST_TEST_ASSERT_EQ_INT(0, memcmp(staging.pixels, source_pixels,
                                      DISPLAY_STAGING_CAPACITY));
    HOST_TEST_ASSERT_EQ_INT(0xa5, staging_memory[DISPLAY_STAGING_CAPACITY]);
    HOST_TEST_ASSERT_EQ_INT(0xa5, staging_memory[DISPLAY_STAGING_CAPACITY + 1]);
}

static void partial_flush_uses_exclusive_end_coordinates(void)
{
    memset(staging_memory, 0, sizeof(staging_memory));
    memset(source_pixels, 0x5c, sizeof(source_pixels));
    display_staging_t staging;
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_OK,
                            display_staging_init(&staging, staging_memory,
                                                 DISPLAY_STAGING_CAPACITY));

    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_OK,
                            display_staging_copy(&staging, 10, 20, 12, 22,
                                                 source_pixels));
    HOST_TEST_ASSERT_EQ_INT(8, staging.flush_size);
    for (size_t i = 0; i < staging.flush_size; ++i) {
        HOST_TEST_ASSERT_EQ_INT(0x5c, staging.pixels[i]);
    }
    HOST_TEST_ASSERT_EQ_INT(0, staging.pixels[staging.flush_size]);
}

static void oversized_flush_is_rejected_without_touching_the_resident_buffer(void)
{
    memset(staging_memory, 0x6d, sizeof(staging_memory));
    display_staging_t staging;
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_OK,
                            display_staging_init(&staging, staging_memory,
                                                 DISPLAY_STAGING_CAPACITY));

    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_TOO_LARGE,
                            display_staging_copy(&staging, 0, 0, 472, 21,
                                                 source_pixels));
    HOST_TEST_ASSERT_EQ_INT(0, staging.flush_size);
    HOST_TEST_ASSERT_EQ_INT(0x6d, staging.pixels[0]);
    HOST_TEST_ASSERT_EQ_INT(0x6d, staging.pixels[DISPLAY_STAGING_CAPACITY - 1]);
}

static void empty_negative_and_overflowing_areas_are_rejected(void)
{
    display_staging_t staging;
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_OK,
                            display_staging_init(&staging, staging_memory,
                                                 DISPLAY_STAGING_CAPACITY));

    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_INVALID,
                            display_staging_copy(&staging, 1, 0, 1, 1,
                                                 source_pixels));
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_INVALID,
                            display_staging_copy(&staging, 0, 1, 1, 1,
                                                 source_pixels));
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_INVALID,
                            display_staging_copy(&staging, -1, 0, 1, 1,
                                                 source_pixels));
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_TOO_LARGE,
                            display_staging_copy(&staging, 0, 0, INT_MAX,
                                                 INT_MAX, source_pixels));
    HOST_TEST_ASSERT_EQ_INT(0, staging.flush_size);
}

static void null_and_undersized_storage_are_rejected(void)
{
    display_staging_t staging;
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_INVALID,
                            display_staging_init(&staging, NULL,
                                                 DISPLAY_STAGING_CAPACITY));
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_TOO_SMALL,
                            display_staging_init(&staging, staging_memory,
                                                 DISPLAY_STAGING_CAPACITY - 1));
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_OK,
                            display_staging_init(&staging, staging_memory,
                                                 DISPLAY_STAGING_CAPACITY));
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_INVALID,
                            display_staging_copy(NULL, 0, 0, 1, 1,
                                                 source_pixels));
    HOST_TEST_ASSERT_EQ_INT(DISPLAY_STAGING_INVALID,
                            display_staging_copy(&staging, 0, 0, 1, 1, NULL));
}

int main(void)
{
    HOST_TEST_RUN(full_twenty_line_flush_copies_exactly_18880_bytes);
    HOST_TEST_RUN(partial_flush_uses_exclusive_end_coordinates);
    HOST_TEST_RUN(oversized_flush_is_rejected_without_touching_the_resident_buffer);
    HOST_TEST_RUN(empty_negative_and_overflowing_areas_are_rejected);
    HOST_TEST_RUN(null_and_undersized_storage_are_rejected);
    return host_test_report("display_staging");
}
