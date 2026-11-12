#include "app.h"
#include "request.h"
#include <stdint.h>
#include <stdio.h>
#include "firmware.h"

void app_init(App *app, char *fw_path, uint32_t fw_version)
{
    if(!app || !fw_path) return;
    app->fw_path = fw_path;
    app->fw_version = fw_version;
}

static bool handle_fw_version(App *app, uint8_t *response, uint16_t response_max_length, uint16_t *response_length)
{
    uint32_t fw_size;
    uint32_t fw_crc32;
    if(!fw_get_metadata(app->fw_path, &fw_size, &fw_crc32)) {
        fprintf(stderr, "[REQUEST_HANDLER]: Failed to get fw metadata\n");
        return false;
    }

    if(!get_fw_version_info_response(response, response_length, response_max_length, app->fw_version, fw_size, fw_crc32)) {
        fprintf(stderr, "[REQUEST_HANDLER]: Failed to create fw metadata response\n");
        return false;
    }

    printf("[REQUEST_HANDLER]: GET_FW_VERSION_RESPONSE(version=%u, size=%u bytes, crc32=%08X)\n",
           app->fw_version, fw_size, fw_crc32);
    return true;
}

static bool handle_fw_chunk(App *app, const GetFwChunkRequest *request,
                            uint8_t *response, uint16_t response_max_length, uint16_t *response_length)
{
    if(!get_fw_chunk_response(response, response_length, response_max_length,
                              app->fw_path, request->fw_chunk_offset, request->fw_chunk_length)) {
        fprintf(stderr, "[REQUEST_HANDLER]: Failed to get fw chunk response\n");
        return false;
    }

    printf("[REQUEST_HANDLER]: GET_FW_CHUNK_RESPONSE(offset=%u, length=%u)\n", request->fw_chunk_offset, request->fw_chunk_length);
    return true;
}

bool app_handle_request(App *app, const uint8_t *request, uint16_t request_length,
                        uint8_t *response, uint16_t response_max_length, uint16_t *response_length)
{
    if(!app || !request || !response || !response_length) return false;

    GetFwChunkRequest chunk_request;
    RequestCmd cmd;
    bool ok;

    if(parse_fw_version_info_request((uint8_t *)request, request_length)) {
        fprintf(stdout, "[REQUEST_HANDLER]: Got GET_FW_VERSION request\n");
        cmd = REQUEST_GET_FW_VERSION;
        ok = handle_fw_version(app, response, response_max_length, response_length);
    } else if(parse_fw_chunk_request((uint8_t *)request, request_length, &chunk_request)) {
        fprintf(stdout, "[REQUEST_HANDLER]: Get GET_FW_CHUNK(offset=%d, length=%d) request.\n", 
                chunk_request.fw_chunk_offset, chunk_request.fw_chunk_length);
        cmd = REQUEST_GET_FW_CHUNK;
        ok = handle_fw_chunk(app, &chunk_request, response, response_max_length, response_length);
    } else {
        fprintf(stderr, "[REQUEST_HANDLER]: Unknown request\n");
        cmd = REQUEST_UNKNOWN;
        ok = false;
    }

    if(ok) return true;
    fprintf(stderr, "[REQUEST_HANDLER]: Error response\n");
    return get_error_response(response, response_length, response_max_length, cmd, RESPONSE_ERR);
}
