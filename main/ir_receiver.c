#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "driver/rmt_rx.h"
#include "esp_log.h"
#include "esp_check.h"

#include "ir_receiver.h"
#include "nec_decoder.h"
#include "ir_button.h"

static const char *TAG = "IR_RECEIVER";
static ir_button_t last_button = IR_B_UNKNOWN;

rmt_channel_handle_t rx_channel = NULL;
QueueHandle_t receive_queue = NULL;

rmt_symbol_word_t raw_symbols[RMT_BUFFER_SIZE];

bool ir_rx_callback(
    rmt_channel_handle_t channel,
    const rmt_rx_done_event_data_t *edata,
    void *user_data)
{
    BaseType_t high_task_wakeup = pdFALSE;

    QueueHandle_t queue = (QueueHandle_t)user_data;

    xQueueSendFromISR(queue, edata, &high_task_wakeup);

    return high_task_wakeup == pdTRUE;
}

void ir_init(void)
{

    receive_queue = xQueueCreate(
        1,
        sizeof(rmt_rx_done_event_data_t));

    ESP_ERROR_CHECK(receive_queue ? ESP_OK : ESP_ERR_NO_MEM);

    rmt_rx_channel_config_t rx_config = {
        .gpio_num = IR_PIN,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .mem_block_symbols = RMT_BUFFER_SIZE,
        .flags.invert_in = false,
        .flags.with_dma = false,
    };

    ESP_ERROR_CHECK(
        rmt_new_rx_channel(&rx_config, &rx_channel));

    rmt_rx_event_callbacks_t callbacks = {
        .on_recv_done = ir_rx_callback,
    };

    ESP_ERROR_CHECK(
        rmt_rx_register_event_callbacks(
            rx_channel,
            &callbacks,
            receive_queue));

    ESP_ERROR_CHECK(rmt_enable(rx_channel));

    ESP_LOGI(TAG, "RMT receiver initialized");
}

void ir_start_receive(void)
{

    rmt_receive_config_t config = {
        .signal_range_min_ns = 1000,
        .signal_range_max_ns = 12000000,
    };

    ESP_ERROR_CHECK(
        rmt_receive(
            rx_channel,
            raw_symbols,
            sizeof(raw_symbols),
            &config));
}

ir_button_t ir_wait_frame()
{
    rmt_rx_done_event_data_t rx_data;

    uint16_t address = 0;
    uint8_t command = 0;

    if (xQueueReceive(
            receive_queue,
            &rx_data,
            portMAX_DELAY))
    {
        nec_frame_type_t result = nec_decode(
            rx_data.received_symbols,
            rx_data.num_symbols,
            &address,
            &command);

        switch (result)
        {
        case NEC_FRAME_NEW:

            last_button = ir_get_button(command);

            ESP_LOGI(TAG, "Button: %s", ir_button_name(last_button));

            return last_button;

        case NEC_FRAME_REPEAT:
            return IR_B_UNKNOWN;
            
        case NEC_FRAME_INVALID:
            return IR_B_UNKNOWN;
        }
    }
    return IR_B_UNKNOWN;
}