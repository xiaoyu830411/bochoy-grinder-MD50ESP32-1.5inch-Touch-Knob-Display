#ifndef ROTATION_ACCELERATION_H
#define ROTATION_ACCELERATION_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool has_previous;
    int previous_direction;
    uint32_t previous_at_ms;
    uint8_t multiplier;
} rotation_acceleration_t;

void rotation_acceleration_reset(rotation_acceleration_t *acceleration);
uint8_t rotation_acceleration_multiplier(rotation_acceleration_t *acceleration,
                                         int direction,
                                         uint32_t occurred_at_ms);

#endif
