#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <driver/rmt_types.h>

typedef enum {
    NEC_FRAME_INVALID,
    NEC_FRAME_NEW,
    NEC_FRAME_REPEAT
} nec_frame_type_t;

nec_frame_type_t nec_decode(
    const rmt_symbol_word_t *symbols,
    size_t count,
    uint16_t *address,
    uint8_t *command
);