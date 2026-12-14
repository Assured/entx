#ifndef ENTX_COMPRESSION_H
#define ENTX_COMPRESSION_H

// Streaming compression counters for the command-line application.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <bzlib.h>
#include <zlib.h>

struct compression {
    z_stream zlib_stream;
    bz_stream bzip2_stream;
    uint64_t zlib_bytes;
    uint64_t bzip2_bytes;
};

// Initialize both compressors on a zero-initialized object.
bool compression_init(struct compression *state);
// Feed the same input bytes to both compressors. The input is not modified.
bool compression_update(struct compression *state, uint8_t *input,
                        size_t length);
// Finish the streams and count their final output, including format overhead.
bool compression_finish(struct compression *state);
// Release both compressors after successful initialization.
void compression_destroy(struct compression *state);

#endif
