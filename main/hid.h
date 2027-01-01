#pragma once

#include <stdio.h>
#include <stdbool.h>
#include "tusb.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "class/hid/hid_device.h"
#include "ir_receiver.h"

extern uint8_t const desc_hid_report[];

#define CONFIG_TOTAL_LEN \
    (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_HID_DESC_LEN)

void hid_init(void);
uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance);
uint16_t tud_hid_get_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t *buffer,
    uint16_t reqlen);
void tud_hid_set_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t const *buffer,
    uint16_t bufsize);

void hid_key_press(uint8_t keycode);
void hid_key_release(void);
void hid_key_tap(uint8_t keycode);
void hid_mouse_click(uint8_t buttons);
void hid_mouse_release(void);
bool hid_mouse_move(int8_t x, int8_t y);
bool hid_mouse_scroll(int8_t vertical, int8_t horizontal);
void hid_key_combo(uint8_t modifiers, uint8_t keycode);
void hid_key_chord(uint8_t keycode_a, uint8_t keycode_b);
void hid_mouse_button_down(uint8_t buttons);
void hid_mouse_button_up(uint8_t buttons);