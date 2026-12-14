
/* ISO 8859/1 Latin-1 "ctype" macro replacements. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern unsigned char isoalpha[32], isoupper[32], isolower[32];

#define isISOspace(x)                                                          \
    ((isascii(((unsigned char)(x))) && isspace(((unsigned char)(x)))) ||       \
     ((x) == 0xA0))
// Check whether the Latin-1 byte is in the alphabetic bitmap.
static inline bool isISOalpha(uint8_t byte) {
    const size_t index = byte / 8;
    const uint32_t mask = UINT32_C(0x80) >> (byte % 8);
    return index < sizeof isoalpha && (isoalpha[index] & mask) != 0;
}

#define isISOupper(x)                                                          \
    ((isoupper[(((unsigned char)(x))) / 8] &                                   \
      (0x80 >> ((((unsigned char)(x))) % 8))) != 0)
#define isISOlower(x)                                                          \
    ((isolower[(((unsigned char)(x))) / 8] &                                   \
      (0x80 >> ((((unsigned char)(x))) % 8))) != 0)
#define isISOprint(x) ((((x) >= ' ') && ((x) <= '~')) || ((x) >= 0xA0))
#define toISOupper(x)                                                          \
    (isISOlower(x) ? (isascii(((unsigned char)(x)))                            \
                          ? toupper(x)                                         \
                          : (((((unsigned char)(x)) != 0xDF) &&                \
                              (((unsigned char)(x)) != 0xFF))                  \
                                 ? (((unsigned char)(x)) - 0x20)               \
                                 : (x)))                                       \
                   : (x))
#define toISOlower(x)                                                          \
    (isISOupper(x)                                                             \
         ? (isascii(((unsigned char)(x))) ? tolower(x)                         \
                                          : (((unsigned char)(x)) + 0x20))     \
         : (x))
