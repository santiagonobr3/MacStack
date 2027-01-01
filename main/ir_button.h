#pragma once

#include <stdint.h>

typedef enum
{
    IR_B_UNKNOWN = -1,
    IR_B_ZERO,
    IR_B_ONE,
    IR_B_TWO,
    IR_B_THREE,
    IR_B_FOUR,
    IR_B_FIVE,
    IR_B_SIX,
    IR_B_SEVEN,
    IR_B_EIGHT,
    IR_B_NINE,
    IR_B_VOL_UP,
    IR_B_VOL_DOWN,
    IR_B_POWER,
    IR_B_REPEAT,
    IR_B_STOP,
    IR_B_PLAY,
    IR_B_BACK,
    IR_B_FORWARD,
    IR_B_EQ,
    IR_B_CH_UP,
    IR_B_CH_DOWN
} ir_button_t;

const char *ir_button_name(ir_button_t button);
ir_button_t ir_get_button(uint8_t command);