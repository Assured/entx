
/* ISO 8859/1 Latin-1 "ctype" macro replacements. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern const uint8_t isoalpha[32];
extern const uint8_t isoupper[32];
extern const uint8_t isolower[32];

#define isISOspace(x)                                                          \
    ((isascii(((uint8_t)(x))) && isspace(((uint8_t)(x)))) || ((x) == 0xA0))
// Check whether the Latin-1 byte is in the alphabetic bitmap.
static inline bool isISOalpha(uint8_t byte) {
    const size_t index = byte / 8;
    const uint32_t mask = UINT32_C(0x80) >> (byte % 8);
    return index < sizeof isoalpha && (isoalpha[index] & mask) != 0;
}

#define isISOupper(x)                                                          \
    ((isoupper[(((uint8_t)(x))) / 8] & (0x80 >> ((((uint8_t)(x))) % 8))) != 0)
#define isISOlower(x)                                                          \
    ((isolower[(((uint8_t)(x))) / 8] & (0x80 >> ((((uint8_t)(x))) % 8))) != 0)
#define isISOprint(x) ((((x) >= ' ') && ((x) <= '~')) || ((x) >= 0xA0))
#define toISOupper(x)                                                          \
    (isISOlower(x)                                                             \
         ? (isascii(((uint8_t)(x)))                                            \
                ? toupper(x)                                                   \
                : (((((uint8_t)(x)) != 0xDF) && (((uint8_t)(x)) != 0xFF))      \
                       ? (((uint8_t)(x)) - 0x20)                               \
                       : (x)))                                                 \
         : (x))
#define toISOlower(x)                                                          \
    (isISOupper(x)                                                             \
         ? (isascii(((uint8_t)(x))) ? tolower(x) : (((uint8_t)(x)) + 0x20))    \
         : (x))
