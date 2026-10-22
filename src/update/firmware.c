#include "firmware.h"
#include <stdio.h>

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
    if(!fw_path || !bytes || !bytes_read || length == 0) return false;

    FILE *f = fopen(fw_path, "rb");
    if(!f) return false;

    bool is_success = true;

    uint32_t fw_size;
    if(!fw_get_size(f, &fw_size) || offset >= fw_size) {
        is_success = false;
        goto close;
    }

    uint32_t fw_bytes_left = fw_size - offset;
    if(length > fw_bytes_left) {
        length = fw_bytes_left;
    }

    if(fseek(f, offset, SEEK_SET) != 0) {
        is_success = false;
        goto close;
    }

    size_t read = fread(bytes, 1, length, f);
    if(read != length) {
        is_success = false;
        goto close;
    }

    *bytes_read = read;

close:
    fclose(f);
    return is_success;
}

bool fw_get_metadata(char *fw_path, uint32_t *version, uint32_t *size)
{
    if(!fw_path) return false;
    FILE *f = fopen(fw_path, "rb");
    if(!f) return false;

    bool is_success = true;

    uint32_t fw_size;
    if(!fw_get_size(f, &fw_size) || fw_size == 0) {
        is_success = false;
        goto close;
    }

    if(version) *version = 1;
    if(size) *size = fw_size;

close:
    fclose(f);
    return is_success;
}

