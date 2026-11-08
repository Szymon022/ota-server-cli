#include "firmware.h"
#include "crc.h"
#include <stdint.h>
#include <stdio.h>

#ifndef FW_VERSION_UINT32
#define FW_VERSION_UINT32 0
#endif

static bool fw_get_size(FILE *f, uint32_t *size)
{
    if(!f || !size) return false;

    if(fseek(f, 0, SEEK_END)) {
        return false;
    }

    long f_size = ftell(f);
    if(f_size < 0) {
        return false;
    }

    *size = (uint32_t)f_size;
    return true;
}

bool fw_get_chunk(char *fw_path, uint32_t offset, uint16_t length, uint8_t *bytes, uint16_t *bytes_read)
{
    if(!fw_path || !bytes || !bytes_read || length == 0) {
        perror("fw_get_chunk: bad input params");
        return false;
    }

    FILE *f = fopen(fw_path, "rb");
    if(!f) {
        perror("Failed to open fw_path");
        return false;
    }

    bool is_success = true;

    uint32_t fw_size;
    if(!fw_get_size(f, &fw_size) || offset >= fw_size) {
        perror("Failed to get fw_size");
        is_success = false;
        goto close;
    }

    uint32_t fw_bytes_left = fw_size - offset;
    if(length > fw_bytes_left) {
        length = fw_bytes_left;
    }

    if(fseek(f, offset, SEEK_SET) != 0) {
        perror("Failed to set fw_offset");
        is_success = false;
        goto close;
    }

    size_t read = fread(bytes, 1, length, f);
    if(read != length) {
        perror("Failed to read bytes");
        is_success = false;
        goto close;
    }

    *bytes_read = read;

close:
    fclose(f);
    return is_success;
}

bool fw_get_metadata(char *fw_path, uint32_t *version, uint32_t *size, uint32_t *crc32)
{
    if(!fw_path) return false;
    FILE *f = fopen(fw_path, "rb");
    if(!f) return false;

    bool is_success = true;

    uint8_t buffer[1024];
    size_t n = 0; 
    uint32_t crc = 0;
    uint32_t fw_size = 0;

    do {
        n = fread(buffer, 1, sizeof(buffer), f);
        if(n > 0) {
            crc = crc32_update(crc, buffer, n);
            fw_size += (uint32_t)n;
        }
    } while(n > 0);

    if(ferror(f)) {
        is_success = false;
        goto close;
    }

    if(version) *version = FW_VERSION_UINT32;
    if(size) *size = fw_size;
    if(crc32) *crc32 = crc;

close:
    fclose(f);
    return is_success;
}

