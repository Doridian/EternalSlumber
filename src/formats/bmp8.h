#ifndef ETERNALSLUMBER_BMP8_H
#define ETERNALSLUMBER_BMP8_H

#include <stddef.h>
#include <stdint.h>

#include "platform/platform.h"

/* Windows DIB headers, read field by field (little-endian). A .bmp file
 * starts with the 14-byte BITMAPFILEHEADER; the 40-byte BITMAPINFOHEADER
 * follows it (and starts cursor and icon images), then the colour table
 * (`colors` B, G, R, x entries) and the rows, bottom-up unless height < 0. */
#define BMP_FILE_HEADER_SIZE 14
#define BMP_INFO_HEADER_SIZE 40

typedef struct {
    char magic[2];     /* +0x00 "BM" */
    uint32_t bits_off; /* +0x0a bfOffBits: the rows, from the file start */
} BmpFileHeader;

typedef struct {
    uint32_t size;        /* +0x00 biSize: the colour table follows after this many bytes */
    int32_t width;        /* +0x04 */
    int32_t height;       /* +0x08 */
    uint16_t bit_count;   /* +0x0e */
    uint32_t compression; /* +0x10 0 = BI_RGB */
    uint32_t colors;      /* +0x20 biClrUsed, 0 = all */
} BmpInfoHeader;

/* Parse BMP_FILE_HEADER_SIZE / BMP_INFO_HEADER_SIZE bytes at p. */
BmpFileHeader bmp_read_file_header(const uint8_t *p);
BmpInfoHeader bmp_read_info_header(const uint8_t *p);

/* Decodes an uncompressed 8-bit Windows BMP (the only kind in the bundles)
 * into an indexed framebuffer, clipped to dst_w x dst_h. Fills palette[256].
 * Returns 0 on unsupported input. */
int bmp8_blit(const uint8_t *data, size_t len, uint8_t *dst, int dst_w, int dst_h, PlatColor *palette, int *out_w,
              int *out_h);

#endif
