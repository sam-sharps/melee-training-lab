#ifndef MELEE_MN_PORTRAIT_H
#define MELEE_MN_PORTRAIT_H

/* The disc bank and four card buffers have an explicit console RAM ceiling.
 * Full-size CI8 and original manual RGBA8 artwork share the same decoder. */
#define MN_CSS_PORTRAIT_BANK_MAX_BYTES (3U * 1024U * 1024U)
#define MN_CSS_PORTRAIT_BUFFER_BYTES (136U * 188U * 4U)

/* Commands 0..127 copy 1..128 literals. Commands 128..255 copy 3..130
 * bytes from a following big-endian u16 backward distance. No allocation,
 * file access or deferred work is permitted in this same-frame operation. */
static inline int mnPortrait_Decode(const unsigned char* source,
                                   unsigned int source_size,
                                   unsigned char* target,
                                   unsigned int target_size)
{
    unsigned int input = 0, output = 0;
    while (input < source_size) {
        unsigned int command = source[input++];
        unsigned int count = (command & 127U) +
                             ((command & 128U) ? 3U : 1U);
        unsigned int distance;
        if (count > target_size - output) return 0;
        if (command & 128U) {
            if (source_size - input < 2) return 0;
            distance = ((unsigned int) source[input] << 8) | source[input + 1];
            input += 2;
            if (distance == 0 || distance > output) return 0;
            while (count--) {
                target[output] = target[output - distance];
                output++;
            }
        } else {
            if (count > source_size - input) return 0;
            while (count--) target[output++] = source[input++];
        }
    }
    return output == target_size;
}

#endif
