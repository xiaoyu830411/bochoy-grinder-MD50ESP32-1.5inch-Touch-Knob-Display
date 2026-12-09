#include "display_staging.h"

#include <string.h>

display_staging_result_t display_staging_init(display_staging_t *staging,
                                              void *storage, size_t capacity)
{
    if (staging == NULL || storage == NULL) {
        return DISPLAY_STAGING_INVALID;
    }
    staging->pixels = storage;
    staging->capacity = capacity;
    staging->flush_size = 0;
    if (capacity < DISPLAY_STAGING_CAPACITY) {
        return DISPLAY_STAGING_TOO_SMALL;
    }
    return DISPLAY_STAGING_OK;
}

display_staging_result_t display_staging_copy(display_staging_t *staging,
                                              int x_start, int y_start,
                                              int x_end, int y_end,
                                              const void *color_map)
{
    if (staging == NULL || staging->pixels == NULL || color_map == NULL ||
        x_start < 0 || y_start < 0 || x_end <= x_start || y_end <= y_start) {
        return DISPLAY_STAGING_INVALID;
    }
    staging->flush_size = 0;
    const size_t width = (size_t)(x_end - x_start);
    const size_t height = (size_t)(y_end - y_start);
    if (width > SIZE_MAX / 2u) {
        return DISPLAY_STAGING_TOO_LARGE;
    }
    const size_t row_bytes = width * 2u;
    if (height > SIZE_MAX / row_bytes) {
        return DISPLAY_STAGING_TOO_LARGE;
    }
    const size_t bytes = row_bytes * height;
    if (bytes > staging->capacity) {
        return DISPLAY_STAGING_TOO_LARGE;
    }
    memcpy(staging->pixels, color_map, bytes);
    staging->flush_size = bytes;
    return DISPLAY_STAGING_OK;
}
