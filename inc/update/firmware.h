#ifndef FIRMWARE_H
#define FIRMWARE_H

#include <stdint.h>
#include <stdbool.h>

bool fw_get_chunk(char *fw_path, uint32_t offset, uint16_t length, uint8_t *bytes, uint16_t *bytes_read);
bool fw_get_metadata(char *fw_path, uint32_t *version, uint32_t *size, uint32_t *crc32);

#endif //FIRMWARE_H
