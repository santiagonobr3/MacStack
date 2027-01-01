idf_component_register(SRCS "ir_receiver.c" "main.c" "config.c" "nec_decoder.c" "ir_button.c" "ir_receiver.c" "hid.c" "macro.c" "macro_storage.c"
                    REQUIRES esp_tinyusb esp_driver_rmt nvs_flash
                    INCLUDE_DIRS ".")
