#include "bmp_writer.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int ensure_parent_directories(const char *filename) {
    char *path = malloc(strlen(filename) + 1);
    if (path == NULL) {
        return -1;
    }
    strcpy(path, filename);

    for (char *separator = path; *separator != '\0'; separator++) {
        if (*separator != '/') {
            continue;
        }

        *separator = '\0';
        if (path[0] != '\0' && mkdir(path, 0755) != 0 && errno != EEXIST) {
            free(path);
            return -1;
        }
        if (path[0] != '\0') {
            struct stat info;
            if (stat(path, &info) != 0) {
                free(path);
                return -1;
            }
            if (!S_ISDIR(info.st_mode)) {
                free(path);
                errno = ENOTDIR;
                return -1;
            }
        }
        *separator = '/';
    }

    free(path);
    return 0;
}

int write_bmp(const char *filename, const uint8_t *pixels, int width, int height) {
    if (filename == NULL || pixels == NULL || width <= 0 || height <= 0) {
        errno = EINVAL;
        return -1;
    }
    if (ensure_parent_directories(filename) != 0) {
        return -1;
    }

    FILE *file = fopen(filename, "wb");
    if (file == NULL) {
        return -1;
    }

    size_t row_size = ((size_t)width * 3 + 3) & ~(size_t)3;
    uint32_t image_size = (uint32_t)(row_size * (size_t)height);
    uint32_t file_size = 54 + image_size;
    uint8_t header[54] = {
        'B', 'M',
        (uint8_t)file_size, (uint8_t)(file_size >> 8),
        (uint8_t)(file_size >> 16), (uint8_t)(file_size >> 24),
        0, 0, 0, 0, 54, 0, 0, 0,
        40, 0, 0, 0,
        (uint8_t)width, (uint8_t)(width >> 8),
        (uint8_t)(width >> 16), (uint8_t)(width >> 24),
        (uint8_t)height, (uint8_t)(height >> 8),
        (uint8_t)(height >> 16), (uint8_t)(height >> 24),
        1, 0, 24, 0,
        0, 0, 0, 0,
        (uint8_t)image_size, (uint8_t)(image_size >> 8),
        (uint8_t)(image_size >> 16), (uint8_t)(image_size >> 24)
    };
    uint8_t row[row_size];

    if (fwrite(header, 1, sizeof(header), file) != sizeof(header)) {
        errno = EIO;
        fclose(file);
        return -1;
    }

    for (int y = height - 1; y >= 0; y--) {
        for (int x = 0; x < width; x++) {
            uint8_t pixel = pixels[(size_t)y * (size_t)width + (size_t)x];
            row[x * 3] = pixel;
            row[x * 3 + 1] = pixel;
            row[x * 3 + 2] = pixel;
        }
        for (size_t i = (size_t)width * 3; i < row_size; i++) {
            row[i] = 0;
        }
        if (fwrite(row, 1, row_size, file) != row_size) {
            errno = EIO;
            fclose(file);
            return -1;
        }
    }

    if (fclose(file) != 0) {
        return -1;
    }
    return 0;
}
