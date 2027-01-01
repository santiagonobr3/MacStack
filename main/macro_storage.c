#include "macro_storage.h"

#include "nvs.h"
#include "nvs_flash.h"

#include <stdio.h>
#include <string.h>

static const char *TAG = "MACRO_STORAGE";

static nvs_handle_t storage_handle;

esp_err_t macro_storage_init(void)
{
    return nvs_open("macros", NVS_READWRITE, &storage_handle);
}

esp_err_t macro_storage_load(
    uint8_t slot,
    macro_definition_t *definition)
{
    if (slot >= MACRO_SLOT_COUNT || definition == NULL)
        return ESP_ERR_INVALID_ARG;

    char key[4];
    snprintf(key, sizeof(key), "m%u", slot);

    size_t size = sizeof(*definition);

    return nvs_get_blob(
        storage_handle,
        key,
        definition,
        &size);
}

esp_err_t macro_storage_load_name(
    uint8_t slot,
    char *name,
    size_t name_size)
{
    if (slot >= MACRO_SLOT_COUNT || name == NULL || name_size == 0)
        return ESP_ERR_INVALID_ARG;

    char key[4];
    snprintf(key, sizeof(key), "n%u", slot);

    return nvs_get_str(storage_handle, key, name, &name_size);
}

esp_err_t macro_storage_save(
    uint8_t slot,
    const macro_definition_t *definition,
    const char *name)
{
    if (slot >= MACRO_SLOT_COUNT || definition == NULL)
        return ESP_ERR_INVALID_ARG;

    char definition_key[4];
    snprintf(definition_key, sizeof(definition_key), "m%u", slot);

    esp_err_t err = nvs_set_blob(
        storage_handle,
        definition_key,
        definition,
        sizeof(*definition));

    if (err != ESP_OK)
        return err;

    if (name != NULL)
    {
        char name_key[4];
        snprintf(name_key, sizeof(name_key), "n%u", slot);

        err = nvs_set_str(storage_handle, name_key, name);
        if (err != ESP_OK)
            return err;
    }

    return nvs_commit(storage_handle);
}