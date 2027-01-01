#include <stdio.h>
#include "tusb.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_mac.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "class/hid/hid_device.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ir_receiver.h"
#include "hid.h"

static const char *TAG = "USB-HID";
static uint8_t mouse_buttons = 0;

uint8_t const desc_hid_report[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(1)),
    TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(2))};

static const char langid[] = {0x09, 0x04, 0x00};
static char serial_number[16];

static const char *string_descriptors[] = {
    langid,
    "StacksLab",
    "MacStack IR Macroboard",
    serial_number,
    "MacStack HID",
    "MacStack Configuration"};

static const tusb_desc_device_t device_descriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,

    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,

    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor = 0xCAD3,
    .idProduct = 0x4001,

    .bcdDevice = 0x0100,

    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,

    .bNumConfigurations = 1};

static const uint8_t config_descriptor[] = {
    TUD_CONFIG_DESCRIPTOR(
        1,
        3,
        0,
        CONFIG_TOTAL_LEN,
        0,
        100),

    TUD_CDC_DESCRIPTOR(
        0,
        5,
        0x81,
        8,
        0x02,
        0x82,
        64),

    TUD_HID_DESCRIPTOR(
        2,
        4,
        HID_ITF_PROTOCOL_KEYBOARD,
        sizeof(desc_hid_report),
        0x83,
        8,
        1)};

void hid_init(void)
{
    tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();

    tusb_cfg.descriptor.device = &device_descriptor;
    tusb_cfg.descriptor.full_speed_config = config_descriptor;

    tusb_cfg.descriptor.string = string_descriptors;

    tusb_cfg.descriptor.string_count =
        sizeof(string_descriptors) / sizeof(string_descriptors[0]);

    uint8_t mac[6];

    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_BASE));

    snprintf(serial_number, sizeof(serial_number),
             "MC-%02X%02X%02X%02X%02X%02X",
             mac[0], mac[1], mac[2],
             mac[3], mac[4], mac[5]);

    ESP_LOGI(TAG, "USB serial: %s", serial_number);

    ESP_LOGI(TAG, "Initializing TinyUSB stack");

    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));

    ESP_LOGI(TAG, "Waiting for USB mount...");

    while (!tud_mounted())
    {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    ESP_LOGI(TAG, "USB device mounted");

    while (!tud_hid_ready())
    {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    ESP_LOGI(TAG, "HID ready");
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
    if (instance == 0)
    {
        return desc_hid_report;
    }

    return NULL;
}

uint16_t tud_hid_get_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t *buffer,
    uint16_t reqlen)
{
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)reqlen;

    return 0;
}

void tud_hid_set_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t const *buffer,
    uint16_t bufsize)
{
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)bufsize;
}

void hid_key_press(uint8_t keycode)
{
    if (!tud_mounted() || !tud_hid_ready())
        return;

    uint8_t keycodes[6] = {keycode};

    tud_hid_keyboard_report(1, 0, keycodes);
}

void hid_key_release(void)
{
    if (!tud_mounted() || !tud_hid_ready())
        return;

    tud_hid_keyboard_report(1, 0, NULL);
}

void hid_key_tap(uint8_t keycode)
{
    hid_key_press(keycode);
    vTaskDelay(pdMS_TO_TICKS(30));

    hid_key_release();
}

static bool hid_mouse_send_report(
    uint8_t buttons,
    int8_t x,
    int8_t y,
    int8_t vertical,
    int8_t horizontal)
{
    while (tud_mounted())
    {
        if (tud_hid_ready() &&
            tud_hid_mouse_report(2, buttons, x, y, vertical, horizontal))
        {
            return true;
        }

        vTaskDelay(1);
    }

    return false;
}

void hid_mouse_click(uint8_t buttons)
{
    if (!hid_mouse_send_report(buttons, 0, 0, 0, 0))
        return;

    vTaskDelay(pdMS_TO_TICKS(1));

    hid_mouse_release();
}

void hid_mouse_release(void)
{
    mouse_buttons = 0;
    hid_mouse_send_report(0, 0, 0, 0, 0);
}

bool hid_mouse_move(int8_t x, int8_t y)
{
    if (x == 0 && y == 0)
        return true;

    return hid_mouse_send_report(mouse_buttons, x, y, 0, 0);
}

bool hid_mouse_scroll(int8_t vertical, int8_t horizontal)
{
    if (vertical == 0 && horizontal == 0)
        return true;

    return hid_mouse_send_report(
        mouse_buttons, 0, 0, vertical, horizontal);
}

void hid_key_combo(uint8_t modifiers, uint8_t keycode)
{
    if (!tud_mounted() || !tud_hid_ready())
        return;

    uint8_t keycodes[6] = {keycode};

    tud_hid_keyboard_report(1, modifiers, keycodes);
}

void hid_key_chord(uint8_t keycode_a, uint8_t keycode_b)
{
    if (!tud_mounted() || !tud_hid_ready())
        return;

    uint8_t keycodes[6] = {keycode_a, keycode_b};

    tud_hid_keyboard_report(1, 0, keycodes);
}

void hid_mouse_button_down(uint8_t buttons)
{
    if (!tud_mounted() || !tud_hid_ready())
        return;

    mouse_buttons |= (buttons & 0x07);

    tud_hid_mouse_report(
        2, mouse_buttons, 0, 0, 0, 0);
}

void hid_mouse_button_up(uint8_t buttons)
{
    if (!tud_mounted() || !tud_hid_ready())
        return;

    mouse_buttons &= ~(buttons & 0x07);

    tud_hid_mouse_report(
        2, mouse_buttons, 0, 0, 0, 0);
}