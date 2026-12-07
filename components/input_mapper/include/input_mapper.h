#ifndef INPUT_MAPPER_H
#define INPUT_MAPPER_H

#include "app_runtime.h"

#include <stdbool.h>

bool input_mapper_knob(int event, app_input_t *input);
bool input_mapper_button(int event, app_input_t *input);
bool input_mapper_swipe(int delta_x, int delta_y, app_input_t *input);

#endif
