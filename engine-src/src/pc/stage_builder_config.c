#include "stage_builder_config.h"
#include "training_retail.h"
#include <string.h>

void pc_builder_config_digest(uint8_t out[20]) {
    memset(out, 0, 20);
}

static unsigned hex_digit(char c) {
    return c <= '9' ? (unsigned)(c - '0') : (unsigned)(c - 'a' + 10);
}

uint64_t pc_builder_expected_iso(uint8_t out[20]) {
    for (size_t i = 0; i < 20; ++i)
        out[i] = (uint8_t)(hex_digit(PC_TRAINING_DISC_SHA1[i * 2]) * 16
                           + hex_digit(PC_TRAINING_DISC_SHA1[i * 2 + 1]));
    return PC_TRAINING_DISC_BYTES;
}
