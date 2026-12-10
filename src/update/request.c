#include "request.h"
#include "firmware.h"
#include <stdio.h>

bool parse_fw_version_info_request(uint8_t *buffer, uint16_t length, uint8_t *app_bank)
{
    if(!buffer || length < 2) return false;

    if(buffer[0] != REQUEST_GET_FW_VERSION) return false;
    if(buffer[1] != 0 && buffer[1] != 1) return false;

    if(app_bank) *app_bank = buffer[1];

    return true;
}

bool parse_fw_chunk_request(uint8_t *buffer, uint16_t length, GetFwChunkRequest *request)
{
    if(!buffer || length < 8) return false; 

    if(buffer[0] != REQUEST_GET_FW_CHUNK) return false;

    uint32_t offset = (uint32_t)buffer[1] | 
        ((uint32_t)buffer[2] << 8) | 
        ((uint32_t)buffer[3] << 16) | 
        ((uint32_t)buffer[4] << 24);
    uint16_t chunk_length = (uint16_t)buffer[5] | (uint16_t)(buffer[6] << 8);
    uint8_t app_bank = buffer[7];

    if(app_bank != 0 && app_bank != 1) return false;

    if(request) {
        request->fw_chunk_length = chunk_length;
        request->fw_chunk_offset = offset;
        request->app_bank = app_bank;
    }

    return true;
}

bool get_fw_version_info_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, uint32_t version, uint32_t total_size, uint32_t crc32)
{
    if(!buffer || !length || max_length < 14) return false;

    buffer[0] = REQUEST_GET_FW_VERSION;
    buffer[1] = RESPONSE_OK;

    buffer[2] = version & 0xff;
    buffer[3] = (version >> 8) & 0xff;
    buffer[4] = (version >> 16) & 0xff;
    buffer[5] = (version >> 24) & 0xff;

    buffer[6] = total_size & 0xff;
    buffer[7] = (total_size >> 8) & 0xff;
    buffer[8] = (total_size >> 16) & 0xff;
    buffer[9] = (total_size >> 24) & 0xff;

    buffer[10] = crc32 & 0xff;
    buffer[11] = (crc32 >> 8) & 0xff;
    buffer[12] = (crc32 >> 16) & 0xff;
    buffer[13] = (crc32 >> 24) & 0xff;

    *length = 14;

    return true;
}

bool get_fw_chunk_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, char *fw_path, uint32_t offset, uint16_t chunk_size)
{
    if(!buffer || !length || max_length < chunk_size + 4 || !fw_path) {
        printf("get_fw_chunk_response: bad params\n");
        return false;
    }

    buffer[0] = REQUEST_GET_FW_CHUNK;
    buffer[1] = RESPONSE_OK;

    // chunk length
    buffer[2] = 0;
    buffer[3] = 0;

    uint8_t *fw_bytes = buffer + 4;
    uint16_t bytes_read;
    if(!fw_get_chunk(fw_path, offset, chunk_size, fw_bytes, &bytes_read)) {
        return false;
    }

    buffer[2] = bytes_read & 0xff;
    buffer[3] = (bytes_read >> 8) & 0xff;

    *length = 4 + bytes_read;
    return true;
}

bool get_error_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, RequestCmd cmd, RequestStatusCode status)
{
    if(!buffer || !length || max_length < 2) return false;

    buffer[0] = cmd;
    buffer[1] = status;
    *length = 2;
    return true;
}
