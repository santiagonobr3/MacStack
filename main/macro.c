#include "macro.h"
#include "macro_storage.h"
#include "hid.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "esp_log.h"
#include "tusb.h"

#include "nvs.h"
#include "nvs_flash.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

static const char *TAG = "MACRO";

static macro_status_t status = MACRO_STOPPED;
static TaskHandle_t macro_task_handle = NULL;
static QueueHandle_t macro_queue = NULL;
static TaskHandle_t macro_controller_handle = NULL;
static volatile bool stop_requested = false;
static macro_definition_t runtime_macros[MACRO_SLOT_COUNT];
static char runtime_macro_names[MACRO_SLOT_COUNT][MACRO_NAME_MAX_BYTES + 1];

typedef enum
{
    MACRO_CMD_TOGGLE,
    MACRO_CMD_FINISHED
} macro_command_type_t;

typedef struct
{
    macro_command_type_t type;
    uint8_t slot;
} macro_command_t;

/* Default macro definitions */
static const macro_action_t macro_0[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_C, 0},
};

static const macro_action_t macro_1[] = {
    {MACRO_ACTION_KEY_DOWN, HID_KEY_3, 0},
    {MACRO_ACTION_DELAY, 50, 0},
    {MACRO_ACTION_KEY_UP, 0, 0},
    {MACRO_ACTION_DELAY, 200, 0},
    {MACRO_ACTION_KEY_DOWN, HID_KEY_4, 0},
    {MACRO_ACTION_DELAY, 300, 0},
    {MACRO_ACTION_KEY_UP, 0, 0},
    {MACRO_ACTION_KEY_CHORD_DOWN, HID_KEY_R, HID_KEY_F},
    {MACRO_ACTION_DELAY, 200, 0},
    {MACRO_ACTION_KEY_UP, 0, 0},
};

static const macro_action_t macro_2[] = {
    {MACRO_ACTION_KEY_DOWN, HID_KEY_3, 0},
    {MACRO_ACTION_DELAY, 300, 0},
    {MACRO_ACTION_KEY_UP, 0, 0},
    {MACRO_ACTION_DELAY, 200, 0},
    {MACRO_ACTION_KEY_DOWN, HID_KEY_4, 0},
    {MACRO_ACTION_DELAY, 300, 0},
    {MACRO_ACTION_KEY_UP, 0, 0},
    {MACRO_ACTION_KEY_CHORD_DOWN, HID_KEY_R, HID_KEY_F},
    {MACRO_ACTION_DELAY, 200, 0},
    {MACRO_ACTION_KEY_UP, 0, 0},
};

static const macro_action_t macro_3[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_D, 0},
};

static const macro_action_t macro_4[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_E, 0},
};

static const macro_action_t macro_5[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_F, 0},
};

static const macro_action_t macro_6[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_G, 0},
};

static const macro_action_t macro_7[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_H, 0},
};

static const macro_action_t macro_8[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_I, 0},
};

static const macro_action_t macro_9[] = {
    {MACRO_ACTION_KEY_TAP, HID_KEY_J, 0},
};

typedef struct
{
    const macro_action_t *actions;
    size_t count;
} macro_static_definition_t;

static const macro_static_definition_t macros[MACRO_SLOT_COUNT] = {
    {macro_0, sizeof(macro_0) / sizeof(macro_0[0])},
    {macro_1, sizeof(macro_1) / sizeof(macro_1[0])},
    {macro_2, sizeof(macro_2) / sizeof(macro_2[0])},
    {macro_3, sizeof(macro_3) / sizeof(macro_3[0])},
    {macro_4, sizeof(macro_4) / sizeof(macro_4[0])},
    {macro_5, sizeof(macro_5) / sizeof(macro_5[0])},
    {macro_6, sizeof(macro_6) / sizeof(macro_6[0])},
    {macro_7, sizeof(macro_7) / sizeof(macro_7[0])},
    {macro_8, sizeof(macro_8) / sizeof(macro_8[0])},
    {macro_9, sizeof(macro_9) / sizeof(macro_9[0])},
};

static void macro_execute(const macro_action_t *actions, size_t count);
static void macro_controller_task(void *arg);
static void macro_task(void *arg);
static bool macro_validate_action(const macro_action_t *action);
static bool macro_validate_definition(
    const macro_definition_t *definition);

static void macro_load_defaults(void)
{
    for (size_t i = 0; i < MACRO_SLOT_COUNT; i++)
    {
        size_t count = macros[i].count;

        if (count > MACRO_MAX_ACTIONS)
            count = MACRO_MAX_ACTIONS;

        memcpy(
            runtime_macros[i].actions,
            macros[i].actions,
            count * sizeof(macro_action_t));

        runtime_macros[i].action_count = (uint8_t)count;
    }
}

void macro_init(void)
{
    macro_queue = xQueueCreate(8, sizeof(macro_command_t));

    macro_load_defaults();
    ESP_ERROR_CHECK(macro_storage_init());

    for (uint8_t i = 0; i < MACRO_SLOT_COUNT; i++)
    {
        macro_definition_t saved;

        esp_err_t err = macro_storage_load(i, &saved);

        if (err == ESP_OK)
        {
            bool valid = macro_validate_definition(&saved);
            if (valid)
            {
                memcpy(runtime_macros[i].actions,
                       saved.actions,
                       saved.action_count * sizeof(macro_action_t));

                runtime_macros[i].action_count = saved.action_count;

                ESP_LOGI(TAG, "Loaded saved macro slot %u", i);
            }
            else
            {
                ESP_LOGW(TAG, "Invalid saved macro slot %u", i);
            }
        }
        else if (err != ESP_ERR_NVS_NOT_FOUND)
        {
            ESP_LOGW(TAG, "Failed to load slot %u: %s",
                     i, esp_err_to_name(err));
        }

        char saved_name[MACRO_NAME_MAX_BYTES + 1] = {0};
        esp_err_t name_err =
            macro_storage_load_name(i, saved_name, sizeof(saved_name));
        if (name_err == ESP_OK)
        {
            memcpy(runtime_macro_names[i], saved_name, sizeof(saved_name));
        }
        else if (name_err != ESP_ERR_NVS_NOT_FOUND)
        {
            ESP_LOGW(TAG, "Failed to load macro name for slot %u: %s",
                     i, esp_err_to_name(name_err));
        }
    }

    if (macro_queue == NULL)
    {
        ESP_LOGE(TAG, "Failed to create macro queue");
        abort();
    }
    if (xTaskCreate(
            macro_controller_task,
            "macro_ctrl",
            4096,
            NULL,
            6,
            &macro_controller_handle) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create macro controller");
        abort();
    }

    ESP_LOGI(TAG, "Macro engine initialized");
}

static void macro_controller_task(void *arg)
{
    macro_command_t command;

    while (1)
    {
        if (xQueueReceive(macro_queue, &command, portMAX_DELAY) != pdPASS)
            continue;

        switch (command.type)
        {
        case MACRO_CMD_TOGGLE:
            if (status == MACRO_STOPPED)
            {
                status = MACRO_RUNNING;
                stop_requested = false;

                if (xTaskCreate(
                        macro_task,
                        "macro_exec",
                        4096,
                        (void *)(uintptr_t)command.slot,
                        5,
                        &macro_task_handle) != pdPASS)
                {
                    status = MACRO_STOPPED;
                    macro_task_handle = NULL;
                    ESP_LOGE(TAG, "Failed to create macro task");
                }
            }
            else if (status == MACRO_RUNNING)
            {
                status = MACRO_STOP_PENDING;
                stop_requested = true;
            }
            break;

        case MACRO_CMD_FINISHED:
            status = MACRO_STOPPED;
            macro_task_handle = NULL;
            stop_requested = false;
            ESP_LOGI(TAG, "Macro slot %u stopped", command.slot);
            break;
        }
    }
}

static void macro_task(void *arg)
{
    uint8_t slot = (uint8_t)(uintptr_t)arg;

    ESP_LOGI(TAG, "Executing macro slot %u", slot);

    macro_execute(
        runtime_macros[slot].actions,
        runtime_macros[slot].action_count);

    macro_command_t finished = {
        .type = MACRO_CMD_FINISHED,
        .slot = slot};

    xQueueSend(macro_queue, &finished, portMAX_DELAY);

    vTaskDelete(NULL);
}

static bool macro_wait_or_stop(uint32_t delay_ms)
{
    const uint32_t interval_ms = 10;
    uint32_t elapsed_ms = 0;

    while (elapsed_ms < delay_ms)
    {
        if (stop_requested)
            return false;

        uint32_t remaining_ms = delay_ms - elapsed_ms;
        uint32_t wait_ms = remaining_ms < interval_ms
                               ? remaining_ms
                               : interval_ms;

        vTaskDelay(pdMS_TO_TICKS(wait_ms));
        elapsed_ms += wait_ms;
    }

    return !stop_requested;
}

static bool macro_send_mouse_delta(int16_t a, int16_t b, bool is_scroll)
{
    int32_t remaining_a = a;
    int32_t remaining_b = b;

    while (remaining_a != 0 || remaining_b != 0)
    {
        if (stop_requested)
            return false;

        int8_t delta_a;
        if (remaining_a > 127)
            delta_a = 127;
        else if (remaining_a < -127)
            delta_a = -127;
        else
            delta_a = (int8_t)remaining_a;

        int8_t delta_b;
        if (remaining_b > 127)
            delta_b = 127;
        else if (remaining_b < -127)
            delta_b = -127;
        else
            delta_b = (int8_t)remaining_b;

        bool sent = is_scroll
                        ? hid_mouse_scroll(delta_a, delta_b)
                        : hid_mouse_move(delta_a, delta_b);
        if (!sent)
            return false;

        remaining_a -= delta_a;
        remaining_b -= delta_b;
    }

    return true;
}

static void macro_execute(const macro_action_t *actions, size_t count)
{
    typedef struct
    {
        size_t start_index;
        uint16_t remaining;
    } macro_loop_frame_t;

    macro_loop_frame_t loop_stack[MACRO_MAX_LOOP_DEPTH];
    uint8_t loop_depth = 0;

    size_t i = 0;

    while (i < count)
    {
        if (stop_requested)
            goto cleanup;

        const macro_action_t *action = &actions[i];

        switch (action->type)
        {
        case MACRO_ACTION_KEY_TAP:
            hid_key_press((uint8_t)action->a);

            if (!macro_wait_or_stop(50))
            {
                hid_key_release();
                goto cleanup;
            }

            hid_key_release();

            if (!macro_wait_or_stop(50))
                goto cleanup;

            i++;
            break;

        case MACRO_ACTION_KEY_DOWN:
            hid_key_press((uint8_t)action->a);
            i++;
            break;

        case MACRO_ACTION_KEY_UP:
            hid_key_release();
            i++;
            break;

        case MACRO_ACTION_MOUSE_CLICK:
            hid_mouse_click((uint8_t)action->a);
            if (!macro_wait_or_stop(4))
                goto cleanup;

            i++;
            break;

        case MACRO_ACTION_MOUSE_MOVE:
            if (!macro_send_mouse_delta(action->a, action->b, false))
                goto cleanup;
            i++;
            break;

        case MACRO_ACTION_MOUSE_SCROLL:
            if (!macro_send_mouse_delta(action->a, action->b, true))
                goto cleanup;
            i++;
            break;

        case MACRO_ACTION_DELAY:
            if (!macro_wait_or_stop((uint32_t)action->a))
                goto cleanup;

            i++;
            break;

        case MACRO_ACTION_KEY_COMBO:
            hid_key_combo((uint8_t)action->a, (uint8_t)action->b);

            if (!macro_wait_or_stop(50))
            {
                hid_key_release();
                goto cleanup;
            }

            hid_key_release();

            if (!macro_wait_or_stop(50))
                goto cleanup;

            i++;
            break;
        case MACRO_ACTION_KEY_CHORD:
            hid_key_chord((uint8_t)action->a, (uint8_t)action->b);

            if (!macro_wait_or_stop(50))
            {
                hid_key_release();
                goto cleanup;
            }

            hid_key_release();

            if (!macro_wait_or_stop(50))
                goto cleanup;

            i++;
            break;
        case MACRO_ACTION_KEY_CHORD_DOWN:
            hid_key_chord((uint8_t)action->a, (uint8_t)action->b);
            i++;
            break;
        case MACRO_ACTION_LOOP_START:
            if (loop_depth >= MACRO_MAX_LOOP_DEPTH)
            {
                ESP_LOGE(TAG, "Maximum loop depth exceeded");
                goto cleanup;
            }

            loop_stack[loop_depth].start_index = i;
            loop_stack[loop_depth].remaining =
                (uint16_t)action->a;

            loop_depth++;
            i++;
            break;
        case MACRO_ACTION_MOUSE_DOWN:
            hid_mouse_button_down((uint8_t)action->a);
            i++;
            break;

        case MACRO_ACTION_MOUSE_UP:
            hid_mouse_button_up((uint8_t)action->a);
            i++;
            break;
        case MACRO_ACTION_LOOP_END:
            if (loop_depth == 0)
            {
                ESP_LOGE(TAG, "Unexpected LOOP_END");
                goto cleanup;
            }

            macro_loop_frame_t *frame =
                &loop_stack[loop_depth - 1];

            if (frame->remaining == MACRO_LOOP_INFINITE ||
                frame->remaining > 1)
            {
                if (frame->remaining != MACRO_LOOP_INFINITE)
                    frame->remaining--;

                i = frame->start_index + 1;

                // Cede tempo ao FreeRTOS entre iterações.
                vTaskDelay(1);
            }
            else
            {
                loop_depth--;
                i++;
            }

            break;

        default:
            ESP_LOGE(TAG, "Unknown action type: %d", action->type);
            goto cleanup;
        }
    }

cleanup:
    hid_key_release();
    hid_mouse_release();
}

static bool macro_validate_action(const macro_action_t *action)
{
    if (action == NULL)
        return false;

    switch (action->type)
    {
    case MACRO_ACTION_KEY_TAP:
    case MACRO_ACTION_KEY_DOWN:
    case MACRO_ACTION_KEY_UP:
        return action->a <= 255;

    case MACRO_ACTION_MOUSE_CLICK:
        return action->a > 0 && action->a <= 7;

    case MACRO_ACTION_MOUSE_MOVE:
    case MACRO_ACTION_MOUSE_SCROLL:
        return action->a != INT16_MIN && action->b != INT16_MIN;

    case MACRO_ACTION_DELAY:
        return action->a <= 30000;
    case MACRO_ACTION_LOOP_START:
        return action->b == 0;

    case MACRO_ACTION_LOOP_END:
        return action->a == 0 && action->b == 0;
    case MACRO_ACTION_KEY_COMBO:
        return action->a <= 255 &&
               action->b > 0 && action->b <= 255;
    case MACRO_ACTION_KEY_CHORD:
        return action->a > 0 && action->a <= 255 &&
               action->b > 0 && action->b <= 255 &&
               action->a != action->b;
    case MACRO_ACTION_KEY_CHORD_DOWN:
        return action->a > 0 && action->a <= 255 &&
               action->b > 0 && action->b <= 255 &&
               action->a != action->b;
    case MACRO_ACTION_MOUSE_DOWN:
    case MACRO_ACTION_MOUSE_UP:
        return action->a > 0 && action->a <= 7 &&
               action->b == 0;
    default:
        return false;
    }
}

static bool macro_validate_definition(
    const macro_definition_t *definition)
{
    if (definition == NULL ||
        definition->action_count > MACRO_MAX_ACTIONS)
        return false;

    size_t loop_stack[MACRO_MAX_LOOP_DEPTH];
    uint8_t depth = 0;

    for (uint8_t i = 0; i < definition->action_count; i++)
    {
        const macro_action_t *action = &definition->actions[i];

        if (!macro_validate_action(action))
            return false;

        if (action->type == MACRO_ACTION_LOOP_START)
        {
            if (depth >= MACRO_MAX_LOOP_DEPTH)
                return false;

            loop_stack[depth++] = i;
        }
        else if (action->type == MACRO_ACTION_LOOP_END)
        {
            if (depth == 0)
                return false;

            size_t start = loop_stack[depth - 1];

            if (i == start + 1)
                return false;

            depth--;
        }
    }

    return depth == 0;
}

bool macro_set_definition(
    uint8_t slot,
    const macro_definition_t *definition,
    const char *name)
{
    if (slot >= MACRO_SLOT_COUNT ||
        !macro_validate_definition(definition) ||
        (name != NULL &&
         strnlen(name, MACRO_NAME_MAX_BYTES + 1) > MACRO_NAME_MAX_BYTES))
    {
        ESP_LOGW(TAG, "Invalid macro definition or name for slot %u", slot);
        return false;
    }

    if (status != MACRO_STOPPED) {
        ESP_LOGW(TAG, "Cannot set macro definition while macro is running");
        return false;
    }

    esp_err_t err = macro_storage_save(slot, definition, name);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to save macro slot %u: %s",
                 slot, esp_err_to_name(err));
        return false;
    }

    memcpy(
        runtime_macros[slot].actions,
        definition->actions,
        definition->action_count * sizeof(macro_action_t));

    runtime_macros[slot].action_count = definition->action_count;

    if (name != NULL)
    {
        memcpy(
            runtime_macro_names[slot],
            name,
            strlen(name) + 1);
    }

    ESP_LOGI(TAG, "Updated macro slot %u", slot);

    return true;
}

bool macro_get_definition(
    uint8_t slot,
    macro_definition_t *definition)
{
    if (slot >= MACRO_SLOT_COUNT || definition == NULL)
        return false;

    const macro_definition_t *source = &runtime_macros[slot];
    if (source->action_count > MACRO_MAX_ACTIONS)
    {
        ESP_LOGE(TAG, "Invalid runtime macro in slot %u", slot);
        return false;
    }

    memset(definition, 0, sizeof(*definition));
    definition->action_count = source->action_count;
    memcpy(
        definition->actions,
        source->actions,
        source->action_count * sizeof(macro_action_t));

    return true;
}

bool macro_get_name(
    uint8_t slot,
    char *name,
    size_t name_size)
{
    if (slot >= MACRO_SLOT_COUNT || name == NULL || name_size == 0)
        return false;

    size_t length = strnlen(
        runtime_macro_names[slot],
        sizeof(runtime_macro_names[slot]));
    if (length >= name_size)
        return false;

    memcpy(name, runtime_macro_names[slot], length + 1);
    return true;
}

void macro_toggle(uint8_t slot)
{
    if (slot > 9 || macro_queue == NULL)
        return;

    macro_command_t command = {
        .type = MACRO_CMD_TOGGLE,
        .slot = slot};

    if (xQueueSend(macro_queue, &command, 0) != pdPASS)
    {
        ESP_LOGW(TAG, "Macro queue full");
    }
}