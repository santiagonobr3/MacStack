#include "config.h"

#include "macro.h"

#include "cJSON.h"
#include "esp_log.h"
#include "tusb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

static const char *TAG = "CONFIG";

#define CONFIG_BUFFER_SIZE 4096

static char rx_buffer[CONFIG_BUFFER_SIZE];
static size_t rx_length = 0;

static void config_process_line(const char *line);
static void config_send_macros(void);
static void config_send_set_macro_result(int slot, bool success);
static bool config_write_bytes(const char *bytes, size_t length);
static bool config_add_action_json(
    cJSON *actions_json,
    const macro_action_t *action);

static bool config_write_bytes(const char *bytes, size_t length)
{
    size_t offset = 0;

    while (offset < length)
    {
        if (!tud_mounted())
            return false;

        uint32_t written = tud_cdc_write(bytes + offset, length - offset);
        offset += written;
        tud_cdc_write_flush();

        if (written == 0)
            vTaskDelay(1);
    }

    return true;
}

static void config_send_set_macro_result(int slot, bool success)
{
    char response[128];
    int length = snprintf(
        response,
        sizeof(response),
        "{\"cmd\":\"set_macro\",\"slot\":%d,\"success\":%s%s}\n",
        slot,
        success ? "true" : "false",
        success ? "" : ",\"error\":\"rejected\"");

    if (length < 0 || (size_t)length >= sizeof(response))
    {
        ESP_LOGE(TAG, "Failed to create set_macro response");
        return;
    }

    if (!config_write_bytes(response, (size_t)length))
        ESP_LOGE(TAG, "Failed to write set_macro response over USB CDC");
}

static bool config_add_action_json(
    cJSON *actions_json,
    const macro_action_t *action)
{
    cJSON *action_json = cJSON_CreateObject();
    if (action_json == NULL)
        return false;

    if (cJSON_AddNumberToObject(
            action_json, "type", action->type) == NULL ||
        cJSON_AddNumberToObject(
            action_json, "a", action->a) == NULL ||
        cJSON_AddNumberToObject(
            action_json, "b", action->b) == NULL)
    {
        cJSON_Delete(action_json);
        return false;
    }

    if (!cJSON_AddItemToArray(actions_json, action_json))
    {
        cJSON_Delete(action_json);
        return false;
    }

    return true;
}

static void config_send_macros(void)
{
    cJSON *response = cJSON_CreateObject();
    cJSON *slots_json = cJSON_CreateArray();
    char *serialized = NULL;

    if (response == NULL || slots_json == NULL)
    {
        ESP_LOGE(TAG, "Failed to allocate macro response");
        goto cleanup;
    }

    if (cJSON_AddStringToObject(response, "cmd", "get_macros") == NULL)
    {
        ESP_LOGE(TAG, "Failed to create macro response command");
        goto cleanup;
    }

    for (uint8_t slot = 0; slot < MACRO_SLOT_COUNT; slot++)
    {
        macro_definition_t definition;
        char name[MACRO_NAME_MAX_BYTES + 1] = {0};
        if (!macro_get_definition(slot, &definition))
        {
            ESP_LOGE(TAG, "Failed to read macro slot %u", slot);
            goto cleanup;
        }
        if (!macro_get_name(slot, name, sizeof(name)))
        {
            ESP_LOGE(TAG, "Failed to read macro name for slot %u", slot);
            goto cleanup;
        }

        cJSON *slot_json = cJSON_CreateObject();
        cJSON *actions_json = cJSON_CreateArray();
        if (slot_json == NULL || actions_json == NULL)
        {
            ESP_LOGE(TAG, "Failed to allocate JSON for macro slot %u", slot);
            cJSON_Delete(slot_json);
            cJSON_Delete(actions_json);
            goto cleanup;
        }

        if (cJSON_AddNumberToObject(slot_json, "slot", slot) == NULL)
        {
            ESP_LOGE(TAG, "Failed to create JSON for macro slot %u", slot);
            cJSON_Delete(slot_json);
            cJSON_Delete(actions_json);
            goto cleanup;
        }

        if (cJSON_AddStringToObject(slot_json, "name", name) == NULL)
        {
            ESP_LOGE(TAG, "Failed to create JSON name for macro slot %u", slot);
            cJSON_Delete(slot_json);
            cJSON_Delete(actions_json);
            goto cleanup;
        }

        if (!cJSON_AddItemToObject(slot_json, "actions", actions_json))
        {
            ESP_LOGE(TAG, "Failed to add actions for macro slot %u", slot);
            cJSON_Delete(slot_json);
            cJSON_Delete(actions_json);
            goto cleanup;
        }

        for (uint8_t i = 0; i < definition.action_count; i++)
        {
            if (!config_add_action_json(
                    actions_json,
                    &definition.actions[i]))
            {
                ESP_LOGE(TAG, "Failed to serialize action %u in slot %u",
                         i, slot);
                cJSON_Delete(slot_json);
                goto cleanup;
            }
        }

        if (!cJSON_AddItemToArray(slots_json, slot_json))
        {
            ESP_LOGE(TAG, "Failed to add macro slot %u to response", slot);
            cJSON_Delete(slot_json);
            goto cleanup;
        }
    }

    if (!cJSON_AddItemToObject(response, "slots", slots_json))
    {
        ESP_LOGE(TAG, "Failed to add macro slots to response");
        goto cleanup;
    }
    slots_json = NULL;

    serialized = cJSON_PrintUnformatted(response);
    if (serialized == NULL)
    {
        ESP_LOGE(TAG, "Failed to serialize macro response");
        goto cleanup;
    }

    size_t response_length = strlen(serialized);
    if (!config_write_bytes(serialized, response_length))
    {
        ESP_LOGE(TAG, "Failed to write macro response over USB CDC");
        goto cleanup;
    }

    if (!config_write_bytes("\n", 1))
        ESP_LOGE(TAG, "Failed to write macro response terminator");

cleanup:
    cJSON_free(serialized);
    cJSON_Delete(slots_json);
    cJSON_Delete(response);
}

static void config_usb_task(void *arg)
{
    uint8_t byte;

    while (1)
    {
        if (tud_cdc_read(&byte, 1) != 1)
        {
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }

        if (byte == '\n')
        {
            rx_buffer[rx_length] = '\0';

            if (rx_length > 0)
                config_process_line(rx_buffer);

            rx_length = 0;
        }
        else if (byte != '\r')
        {
            if (rx_length < CONFIG_BUFFER_SIZE - 1)
                rx_buffer[rx_length++] = (char)byte;
            else
                rx_length = 0;
        }
    }
}

static void config_process_line(const char *line)
{
    cJSON *root = cJSON_Parse(line);

    if (root == NULL)
    {
        ESP_LOGW(TAG, "Invalid JSON");
        return;
    }

    cJSON *cmd = cJSON_GetObjectItem(root, "cmd");

    if (!cJSON_IsString(cmd))
    {
        ESP_LOGW(TAG, "Missing command");
        cJSON_Delete(root);
        return;
    }

    if (strcmp(cmd->valuestring, "get_macros") == 0)
    {
        config_send_macros();
    }
    else if (strcmp(cmd->valuestring, "set_macro") == 0)
    {
        cJSON *slot_json = cJSON_GetObjectItem(root, "slot");
        cJSON *actions_json = cJSON_GetObjectItem(root, "actions");
        cJSON *name_json = cJSON_GetObjectItem(root, "name");
        int slot = cJSON_IsNumber(slot_json) ? slot_json->valueint : -1;

        if (!cJSON_IsNumber(slot_json) ||
            !cJSON_IsArray(actions_json))
        {
            ESP_LOGW(TAG, "Invalid macro request");
            config_send_set_macro_result(slot, false);
            cJSON_Delete(root);
            return;
        }

        if (slot < 0 || slot >= MACRO_SLOT_COUNT)
        {
            ESP_LOGW(TAG, "Invalid slot");
            config_send_set_macro_result(slot, false);
            cJSON_Delete(root);
            return;
        }

        const char *name = NULL;
        if (name_json != NULL)
        {
            if (!cJSON_IsString(name_json) ||
                name_json->valuestring == NULL ||
                strnlen(name_json->valuestring, MACRO_NAME_MAX_BYTES + 1) >
                    MACRO_NAME_MAX_BYTES)
            {
                ESP_LOGW(TAG, "Invalid macro name");
                config_send_set_macro_result(slot, false);
                cJSON_Delete(root);
                return;
            }

            name = name_json->valuestring;
        }

        macro_definition_t definition = {0};

        cJSON *item;
        cJSON_ArrayForEach(item, actions_json)
        {
            if (definition.action_count >= MACRO_MAX_ACTIONS)
            {
                ESP_LOGW(TAG, "Too many actions for macro slot %d", slot);
                config_send_set_macro_result(slot, false);
                cJSON_Delete(root);
                return;
            }

            cJSON *type = cJSON_GetObjectItem(item, "type");
            cJSON *a = cJSON_GetObjectItem(item, "a");
            cJSON *b = cJSON_GetObjectItem(item, "b");

            if (!cJSON_IsNumber(type) ||
                !cJSON_IsNumber(a) ||
                !cJSON_IsNumber(b) ||
                type->valuedouble != (double)type->valueint ||
                a->valuedouble < INT16_MIN ||
                a->valuedouble > INT16_MAX ||
                a->valuedouble != (double)a->valueint ||
                b->valuedouble < INT16_MIN ||
                b->valuedouble > INT16_MAX ||
                b->valuedouble != (double)b->valueint)
            {
                ESP_LOGW(TAG, "Invalid action");
                config_send_set_macro_result(slot, false);
                cJSON_Delete(root);
                return;
            }

            macro_action_t *action =
                &definition.actions[definition.action_count++];

            action->type = (macro_action_type_t)type->valueint;
            action->a = (int16_t)a->valueint;
            action->b = (int16_t)b->valueint;
        }

        bool configured = macro_set_definition(slot, &definition, name);
        if (configured)
            ESP_LOGI(TAG, "Macro slot %d configured", slot);
        else
            ESP_LOGW(TAG, "Failed to configure slot %d", slot);

        config_send_set_macro_result(slot, configured);
    }
    else
    {
        ESP_LOGW(TAG, "Unknown command");
    }

    cJSON_Delete(root);
}

void config_init(void)
{
    if (xTaskCreate(
            config_usb_task,
            "config_usb",
            4096,
            NULL,
            5,
            NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create USB configuration task");
        abort();
    }

    ESP_LOGI(TAG, "Configuration USB CDC initialized");
}