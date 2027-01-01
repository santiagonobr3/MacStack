#include "nec_decoder.h"

#define NEC_LEADER_LOW_MIN   8000
#define NEC_LEADER_LOW_MAX   10000

#define NEC_LEADER_HIGH_MIN  4000
#define NEC_LEADER_HIGH_MAX  5000

#define NEC_REPEAT_HIGH_MIN  2000
#define NEC_REPEAT_HIGH_MAX  2500

#define NEC_BIT_MARK_MIN     400
#define NEC_BIT_MARK_MAX     750

#define NEC_ZERO_MIN         350
#define NEC_ZERO_MAX         800

#define NEC_ONE_MIN          1400
#define NEC_ONE_MAX          1900

static bool in_range(uint16_t value, uint16_t min, uint16_t max)
{
    return value >= min && value <= max;
}

nec_frame_type_t nec_decode(
    const rmt_symbol_word_t *symbols,
    size_t count,
    uint16_t *address,
    uint8_t *command
)
{
    if (!symbols || !address || !command)
        return NEC_FRAME_INVALID;

    // NEC repeat frame
    if (count == 2) {
        const rmt_symbol_word_t *s = &symbols[0];

        if (
            in_range(s->duration0, NEC_LEADER_LOW_MIN, NEC_LEADER_LOW_MAX) &&
            in_range(s->duration1, NEC_REPEAT_HIGH_MIN, NEC_REPEAT_HIGH_MAX) &&
            in_range(symbols[1].duration0, NEC_BIT_MARK_MIN, NEC_BIT_MARK_MAX)
        ) {
            return NEC_FRAME_REPEAT;
        }

        return NEC_FRAME_INVALID;
    }

    // NEC normal frame: 1 leader + 32 bits + 1 final mark
    if (count != 34)
        return NEC_FRAME_INVALID;

    const rmt_symbol_word_t *leader = &symbols[0];

    if (
        !in_range(leader->duration0, NEC_LEADER_LOW_MIN, NEC_LEADER_LOW_MAX) ||
        !in_range(leader->duration1, NEC_LEADER_HIGH_MIN, NEC_LEADER_HIGH_MAX)
    ) {
        return NEC_FRAME_INVALID;
    }

    uint8_t bytes[4] = {0};

    for (int i = 0; i < 32; i++) {
        const rmt_symbol_word_t *s = &symbols[i + 1];

        if (!in_range(s->duration0, NEC_BIT_MARK_MIN, NEC_BIT_MARK_MAX))
            return NEC_FRAME_INVALID;

        if (in_range(s->duration1, NEC_ONE_MIN, NEC_ONE_MAX)) {
            bytes[i / 8] |= (1U << (i % 8));
        }
        else if (!in_range(s->duration1, NEC_ZERO_MIN, NEC_ZERO_MAX)) {
            return NEC_FRAME_INVALID;
        }
    }

    // Validate standard NEC complement bytes
    if ((uint8_t)~bytes[0] != bytes[1])
        return NEC_FRAME_INVALID;

    if ((uint8_t)~bytes[2] != bytes[3])
        return NEC_FRAME_INVALID;

    *address = bytes[0];
    *command = bytes[2];

    return NEC_FRAME_NEW;
}