#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define MACRO_SLOT_COUNT 10
#define MACRO_MAX_ACTIONS 64
#define MACRO_NAME_MAX_BYTES 31

typedef enum
{
    MACRO_STOPPED,
    MACRO_RUNNING,
    MACRO_STOP_PENDING
} macro_status_t;

#define MACRO_MAX_LOOP_DEPTH 4
#define MACRO_LOOP_INFINITE 0

typedef enum
{
    MACRO_ACTION_KEY_TAP,
    MACRO_ACTION_KEY_DOWN,
    MACRO_ACTION_KEY_UP,
    MACRO_ACTION_MOUSE_CLICK,
    MACRO_ACTION_MOUSE_MOVE,
    MACRO_ACTION_MOUSE_SCROLL,
    MACRO_ACTION_DELAY,

    MACRO_ACTION_LOOP_START,
    MACRO_ACTION_LOOP_END,

    MACRO_ACTION_MOUSE_DOWN,
    MACRO_ACTION_MOUSE_UP,

    MACRO_ACTION_KEY_COMBO,
    MACRO_ACTION_KEY_CHORD,
    MACRO_ACTION_KEY_CHORD_DOWN
} macro_action_type_t;
typedef struct
{
    macro_action_type_t type;
    int16_t a;
    int16_t b;
} macro_action_t;

typedef struct
{
    uint8_t action_count;
    macro_action_t actions[MACRO_MAX_ACTIONS];
} macro_definition_t;

void macro_init(void);
void macro_toggle(uint8_t slot);
bool macro_get_definition(
    uint8_t slot,
    macro_definition_t *definition);
bool macro_set_definition(
    uint8_t slot,
    const macro_definition_t *definition,
    const char *name);
bool macro_get_name(
    uint8_t slot,
    char *name,
    size_t name_size);