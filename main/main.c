#include "ir_button.h"
#include "ir_receiver.h"
#include "hid.h"
#include "macro.h"
#include "config.h"

#include "esp_log.h"
#include "nvs_flash.h"

static const char *TAG = "MAIN";

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    ESP_ERROR_CHECK(ret);
    ir_init();
    hid_init();
    macro_init();
    config_init();

    while (1)
    {
        ir_start_receive();

        ir_button_t button = ir_wait_frame();

        if (button >= IR_B_ZERO && button <= IR_B_NINE)
        {
            uint8_t slot = (button == IR_B_ZERO)
                               ? 0
                               : (uint8_t)button;

            ESP_LOGI(TAG, "Macro slot: %u", slot);

            macro_toggle(slot);
        }
    }
}