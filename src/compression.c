// Count complete zlib and bzip2 streams without retaining their output.
#include "compression.h"

#include <limits.h>

enum { OUTPUT_SIZE = 8192 };

// Release the selected compressor contexts, including after a streaming error.
void compression_destroy(struct compression *state) {
    if (state->zlib_enabled) {
        deflateEnd(&state->zlib_stream);
    }
    if (state->bzip2_enabled) {
        BZ2_bzCompressEnd(&state->bzip2_stream);
    }
}

// Initialize the selected streams and release zlib if bzip2 setup fails.
bool compression_init(struct compression *state, bool enable_zlib,
                      bool enable_bzip2) {
    if (enable_zlib &&
        deflateInit(&state->zlib_stream, Z_DEFAULT_COMPRESSION) != Z_OK) {
        return false;
    }
    state->zlib_enabled = enable_zlib;

    if (enable_bzip2 &&
        BZ2_bzCompressInit(&state->bzip2_stream, 9, 0, 0) != BZ_OK) {
        compression_destroy(state);
        return false;
    }
    state->bzip2_enabled = enable_bzip2;
    return true;
}

// Count produced bytes without relying on the compressor's counter width.
static bool count_output(uint64_t *total, uint32_t produced) {
    if (*total > UINT64_MAX - produced) {
        return false;
    }
    *total += produced;
    return true;
}

// Consume one input chunk or finish zlib, draining output as needed.
static bool pump_zlib(struct compression *state, int action) {
    z_stream *stream = &state->zlib_stream;
    uint8_t output[OUTPUT_SIZE];

    do {
        stream->next_out = output;
        stream->avail_out = sizeof output;
        const int result = deflate(stream, action);
        if (result != Z_OK && result != Z_STREAM_END) {
            return false;
        }
        if (!count_output(&state->zlib_bytes,
                          sizeof output - stream->avail_out)) {
            return false;
        }
        if (result == Z_STREAM_END) {
            return action == Z_FINISH;
        }
    } while (action == Z_FINISH || stream->avail_in != 0);

    return true;
}

// Consume one input chunk or finish bzip2, draining output as needed.
static bool pump_bzip2(struct compression *state, int action) {
    bz_stream *stream = &state->bzip2_stream;
    char output[OUTPUT_SIZE];
    const int progress = action == BZ_FINISH ? BZ_FINISH_OK : BZ_RUN_OK;

    do {
        stream->next_out = output;
        stream->avail_out = sizeof output;
        const int result = BZ2_bzCompress(stream, action);
        if (result != progress && result != BZ_STREAM_END) {
            return false;
        }
        if (!count_output(&state->bzip2_bytes,
                          sizeof output - stream->avail_out)) {
            return false;
        }
        if (result == BZ_STREAM_END) {
            return action == BZ_FINISH;
        }
    } while (action == BZ_FINISH || stream->avail_in != 0);

    return true;
}

// Provide the same bounded input chunk to the two compressor APIs.
bool compression_update(struct compression *state, uint8_t *input,
                        size_t length) {
    if (length == 0) {
        return true;
    }
    if (length > UINT_MAX) {
        return false;
    }

    if (state->zlib_enabled) {
        state->zlib_stream.next_in = input;
        state->zlib_stream.avail_in = (unsigned int)length;
        if (!pump_zlib(state, Z_NO_FLUSH)) {
            return false;
        }
    }

    if (state->bzip2_enabled) {
        state->bzip2_stream.next_in = (char *)input;
        state->bzip2_stream.avail_in = (unsigned int)length;
        if (!pump_bzip2(state, BZ_RUN)) {
            return false;
        }
    }
    return true;
}

// Finish the selected streams, counting their format trailers.
bool compression_finish(struct compression *state) {
    state->zlib_stream.next_in = NULL;
    state->bzip2_stream.next_in = NULL;
    return (!state->zlib_enabled || pump_zlib(state, Z_FINISH)) &&
           (!state->bzip2_enabled || pump_bzip2(state, BZ_FINISH));
}
