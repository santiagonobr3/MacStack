#pragma once

#include "macro.h"
#include "esp_err.h"

esp_err_t macro_storage_init(void);

esp_err_t macro_storage_load(
    uint8_t slot,
    macro_definition_t *definition);

esp_err_t macro_storage_load_name(
    uint8_t slot,
    char *name,
    size_t name_size);

esp_err_t macro_storage_save(
    uint8_t slot,
    const macro_definition_t *definition,
    const char *name);