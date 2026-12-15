// Grayscale PNG output using the zlib dependency already used by entx.
#include "byte_image.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

// Store an integer in the PNG network byte order.
static void put_u32(uint8_t bytes[4], uint32_t value) {
    for (size_t i = 0; i < 4; i++) {
        bytes[i] = (uint8_t)(value >> (24 - 8 * i));
    }
}

// Write a PNG chunk with a checksum over its type and payload.
static bool write_chunk(FILE *file, const char type[4], const uint8_t *data,
                        uint32_t length) {
    uint8_t encoded[4];
    put_u32(encoded, length);
    if (fwrite(encoded, 1, sizeof encoded, file) != sizeof encoded ||
        fwrite(type, 1, 4, file) != 4) {
        return false;
    }

    uint32_t checksum = (uint32_t)crc32(0, (const uint8_t *)type, 4);
    if (length != 0) {
        if (fwrite(data, 1, length, file) != length) {
            return false;
        }
        checksum = (uint32_t)crc32(checksum, data, length);
    }
    put_u32(encoded, checksum);
    return fwrite(encoded, 1, sizeof encoded, file) == sizeof encoded;
}

// Retain at most the first BYTE_IMAGE_WIDTH * BYTE_IMAGE_ROWS input bytes.
void byte_image_add(struct byte_image *image, const uint8_t *input,
                    size_t length) {
    while (length > 0 && image->pixels < BYTE_IMAGE_WIDTH * BYTE_IMAGE_ROWS) {
        const size_t row = image->pixels / BYTE_IMAGE_WIDTH;
        const size_t column = image->pixels % BYTE_IMAGE_WIDTH;
        const size_t available = BYTE_IMAGE_WIDTH - column;
        const size_t count = length < available ? length : available;
        memcpy(&image->rows[row][column + 1], input, count);
        image->pixels += count;
        input += count;
        length -= count;
    }
}

// Write the PNG signature, grayscale header, compressed rows, and end chunk.
static bool write_png(FILE *file, const struct byte_image *image) {
    static const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t header[13] = {0};
    const size_t height =
        image->pixels == 0 ? 1 : (image->pixels - 1) / BYTE_IMAGE_WIDTH + 1;
    put_u32(header, BYTE_IMAGE_WIDTH);
    put_u32(&header[4], (uint32_t)height);
    header[8] = 8; // Eight bits per grayscale sample.

    const size_t raw_size = height * sizeof image->rows[0];
    uLongf compressed_size = compressBound(raw_size);
    uint8_t *compressed = malloc(compressed_size);
    if (compressed == NULL) {
        return false;
    }

    const int result =
        compress2(compressed, &compressed_size, &image->rows[0][0], raw_size,
                  Z_DEFAULT_COMPRESSION);
    if (result != Z_OK) {
        free(compressed);
        errno = result == Z_MEM_ERROR ? ENOMEM : EIO;
        return false;
    }

    const bool written =
        fwrite(signature, 1, sizeof signature, file) == sizeof signature &&
        write_chunk(file, "IHDR", header, sizeof header) &&
        write_chunk(file, "IDAT", compressed, (uint32_t)compressed_size) &&
        write_chunk(file, "IEND", NULL, 0);
    free(compressed);
    return written;
}

// Refuse to overwrite existing files and remove incomplete output on error.
bool byte_image_write(const struct byte_image *image, const char *path) {
    const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        return false;
    }
    FILE *file = fdopen(fd, "wb");
    if (file == NULL) {
        const int error = errno;
        close(fd);
        unlink(path);
        errno = error;
        return false;
    }

    const bool written = write_png(file, image);
    const int write_error = errno;
    const bool closed = fclose(file) == 0;
    if (!written || !closed) {
        const int error = written ? errno : write_error;
        unlink(path);
        errno = error;
        return false;
    }
    return true;
}
