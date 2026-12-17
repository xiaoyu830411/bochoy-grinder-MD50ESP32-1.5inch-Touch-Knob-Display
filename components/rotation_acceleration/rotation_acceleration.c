#include "rotation_acceleration.h"

void rotation_acceleration_reset(rotation_acceleration_t *acceleration)
{
    *acceleration = (rotation_acceleration_t){0};
}

uint8_t rotation_acceleration_multiplier(rotation_acceleration_t *acceleration,
                                         int direction,
                                         uint32_t occurred_at_ms)
{
    uint8_t multiplier = 1;
    if (acceleration->has_previous &&
        direction == acceleration->previous_direction) {
        const uint32_t elapsed_ms = occurred_at_ms - acceleration->previous_at_ms;
        if (elapsed_ms == 0) {
            multiplier = acceleration->multiplier;
        } else if (elapsed_ms <= 50) {
            multiplier = 10;
        } else if (elapsed_ms <= 100) {
            multiplier = 5;
        } else if (elapsed_ms <= 200) {
            multiplier = 2;
        }
    }
    acceleration->has_previous = true;
    acceleration->previous_direction = direction;
    acceleration->previous_at_ms = occurred_at_ms;
    acceleration->multiplier = multiplier;
    return multiplier;
}
