#pragma once

#include "driver/gpio.h"

#include "ir_button.h"

#define IR_PIN GPIO_NUM_38
#define RMT_RESOLUTION_HZ 1000000
#define RMT_BUFFER_SIZE 64

void ir_init(void);
void ir_start_receive(void);
ir_button_t ir_wait_frame(void);