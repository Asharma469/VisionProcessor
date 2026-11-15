#ifndef BMP_WRITER_H
#define BMP_WRITER_H

#include <stdint.h>

int write_bmp(const char *filename, const uint8_t *pixels, int width, int height);

#endif
