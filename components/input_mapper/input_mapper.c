#include "input_mapper.h"

#include "iot_button.h"
#include "iot_knob.h"

#include <stdlib.h>

bool input_mapper_swipe(int delta_x, int delta_y, app_input_t *input)
{
    const int horizontal = abs(delta_x);
    const int vertical = abs(delta_y);
    if (horizontal <= 38 && vertical <= 38) {
        return false;
    }
    if (horizontal >= vertical) {
        *input = (app_input_t){
            .type = APP_INPUT_SWIPE,
            .value = delta_x < 0 ? 1 : -1,
        };
    } else {
        *input = (app_input_t){
            .type = delta_y < 0 ? APP_INPUT_ADD_STEP : APP_INPUT_DELETE_STEP,
        };
    }
    return true;
}

bool input_mapper_knob(int event, app_input_t *input)
{
    if (event != KNOB_LEFT && event != KNOB_RIGHT) {
        return false;
    }
    *input = (app_input_t){
        .type = APP_INPUT_ROTATE,
        .value = event == KNOB_LEFT ? 1 : -1,
    };
    return true;
}

bool input_mapper_button(int event, app_input_t *input)
{
    if (event != BUTTON_PRESS_DOWN && event != BUTTON_PRESS_UP) {
        return false;
    }
    *input = (app_input_t){
        .type = event == BUTTON_PRESS_DOWN
            ? APP_INPUT_PRESS_DOWN : APP_INPUT_PRESS_UP,
    };
    return true;
}
