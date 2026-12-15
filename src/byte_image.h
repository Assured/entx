#ifndef ENTX_BYTE_IMAGE_H
#define ENTX_BYTE_IMAGE_H

// Capture a bounded prefix of the raw input as an 8-bit grayscale PNG.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { BYTE_IMAGE_WIDTH = 256, BYTE_IMAGE_ROWS = 256 };

struct byte_image {
    // Each PNG scanline starts with a zero byte for the None filter.
    uint8_t rows[BYTE_IMAGE_ROWS][BYTE_IMAGE_WIDTH + 1];
    size_t pixels;
};

// Copy raw bytes in row order until the image is full.
void byte_image_add(struct byte_image *image, const uint8_t *input,
                    size_t length);
// Create a PNG at a new path. Return false and set errno on failure.
bool byte_image_write(const struct byte_image *image, const char *path);

#endif
