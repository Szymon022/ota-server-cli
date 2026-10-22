#include "request.h"
#include "firmware.h"

bool parse_fw_version_info_request(uint8_t *buffer, uint16_t length)
{
    if(!buffer || length < 1) return false;

    if(buffer[0] != REQUEST_GET_FW_VERSION) return false;
    return true;
}

bool parse_fw_chunk_request(uint8_t *buffer, uint16_t length, GetFwChunkRequest *request)
{
    if(!buffer || length < 6) return false; 

    if(buffer[0] != REQUEST_GET_FW_CHUNK) return false;

    uint32_t offset = (buffer[1] << 24) | (buffer[2] << 16) | (buffer[3] << 8) | (buffer[4] & 0xff);
    uint8_t chunk_length = buffer[5];

    if(request) {
        request->fw_chunk_length = chunk_length;
        request->fw_chunk_offset = offset;
    }

    return true;
}

bool get_fw_version_info_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, uint32_t version, uint32_t total_size)
{
    if(!buffer || !length || max_length < 10) return false;

    buffer[0] = REQUEST_GET_FW_VERSION;
    buffer[1] = RESPONSE_OK;

    buffer[2] = (version >> 24) & 0xff;
    buffer[3] = (version >> 16) & 0xff;
    buffer[4] = (version >> 8) & 0xff;
    buffer[5] = version & 0xff;

    buffer[6] = (total_size >> 24) & 0xff;
    buffer[7] = (total_size >> 16) & 0xff;
    buffer[8] = (total_size >> 8) & 0xff;
    buffer[9] = total_size & 0xff;

    *length = 10;

    return true;
}

bool get_fw_chunk_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, char *fw_path, uint32_t offset, uint16_t chunk_size)
{
    if(!buffer || !length || max_length < chunk_size + 4) return false;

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

    buffer[2] = (bytes_read >> 8) & 0xff;
    buffer[3] = bytes_read & 0xff;
    return true;
}

bool get_error_response(uint8_t *buffer, uint16_t length, RequestCmd cmd, RequestStatusCode status)
{
    if(!buffer || length < 2) return false;

    buffer[0] = cmd;
    buffer[1] = status;
    return true;
}
