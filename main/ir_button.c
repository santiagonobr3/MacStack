#include "ir_button.h"
#include "esp_log.h"

#include <stdint.h>

static const char *TAG = "IR_RECEIVER";

ir_button_t ir_get_button(uint8_t command)
{
    switch (command)
    {
    case 0x16:
        return IR_B_ZERO;
    case 0x0C:
        return IR_B_ONE;
    case 0x18:
        return IR_B_TWO;
    case 0x5E:
        return IR_B_THREE;
    case 0x08:
        return IR_B_FOUR;
    case 0x1C:
        return IR_B_FIVE;
    case 0x5A:
        return IR_B_SIX;
    case 0x42:
        return IR_B_SEVEN;
    case 0x52:
        return IR_B_EIGHT;
    case 0x4A:
        return IR_B_NINE;
    case 0x46:
        return IR_B_VOL_UP;
    case 0x15:
        return IR_B_VOL_DOWN;
    case 0x45:
        return IR_B_POWER;
    case 0x0D:
        return IR_B_REPEAT;
    case 0x47:
        return IR_B_STOP;
    case 0x40:
        return IR_B_PLAY;
    case 0x44:
        return IR_B_BACK;
    case 0x43:
        return IR_B_FORWARD;
    case 0x19:
        return IR_B_EQ;
    case 0x09:
        return IR_B_CH_UP;
    case 0x07:
        return IR_B_CH_DOWN;
    default:
        ESP_LOGW(TAG, "Unknown command code received: %02X", command);
        return IR_B_UNKNOWN; // Invalid button
    }
}

const char *ir_button_name(ir_button_t button)
{
    switch (button) {
        case IR_B_ZERO:      return "ZERO";
        case IR_B_ONE:       return "ONE";
        case IR_B_TWO:       return "TWO";
        case IR_B_THREE:     return "THREE";
        case IR_B_FOUR:      return "FOUR";
        case IR_B_FIVE:      return "FIVE";
        case IR_B_SIX:       return "SIX";
        case IR_B_SEVEN:     return "SEVEN";
        case IR_B_EIGHT:     return "EIGHT";
        case IR_B_NINE:      return "NINE";
        case IR_B_VOL_UP:    return "VOL_UP";
        case IR_B_VOL_DOWN:  return "VOL_DOWN";
        case IR_B_POWER:     return "POWER";
        case IR_B_REPEAT:    return "REPEAT";
        case IR_B_STOP:      return "STOP";
        case IR_B_PLAY:      return "PLAY";
        case IR_B_BACK:      return "BACK";
        case IR_B_FORWARD:   return "FORWARD";
        case IR_B_EQ:        return "EQ";
        case IR_B_CH_UP:     return "CH_UP";
        case IR_B_CH_DOWN:   return "CH_DOWN";
        default:             return "UNKNOWN";
    }
}
