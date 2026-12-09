#ifndef DISPLAY_STAGING_H
#define DISPLAY_STAGING_H

#include <stddef.h>
#include <stdint.h>

#define DISPLAY_STAGING_CAPACITY (472u * 20u * 2u)
_Static_assert(DISPLAY_STAGING_CAPACITY == 18880u,
               "The resident DMA staging buffer must hold 20 RGB565 rows");

typedef enum {
    DISPLAY_STAGING_OK = 0,
    DISPLAY_STAGING_INVALID,
    DISPLAY_STAGING_TOO_SMALL,
    DISPLAY_STAGING_TOO_LARGE
} display_staging_result_t;

typedef struct {
    uint8_t *pixels;
    size_t capacity;
    size_t flush_size;
} display_staging_t;

display_staging_result_t display_staging_init(display_staging_t *staging,
                                              void *storage, size_t capacity);
display_staging_result_t display_staging_copy(display_staging_t *staging,
                                              int x_start, int y_start,
                                              int x_end, int y_end,
                                              const void *color_map);

#endif
