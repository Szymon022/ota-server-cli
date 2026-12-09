#ifndef FIRMWARE_H
#define FIRMWARE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    const char *path;
    size_t size;
    uint32_t crc32;
} FirmwareImage;

bool fw_get_chunk(char *fw_path, uint32_t offset, uint16_t length, uint8_t *bytes, uint16_t *bytes_read);
bool fw_get_metadata(char *fw_path, uint32_t *size, uint32_t *crc32);

#endif //FIRMWARE_H
