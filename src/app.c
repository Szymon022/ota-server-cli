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
        fprintf(stderr, "Failed to get fw metadata\n");
        return false;
    }

    if(!get_fw_version_info_response(response, response_length, response_max_length, app->fw_version, fw_size, fw_crc32)) {
        fprintf(stderr, "Failed to create fw metadata response\n");
        return false;
    }

    printf("GET_FW_VERSION: version=%u, size=%u bytes, crc32=%08X\n",
           app->fw_version, fw_size, fw_crc32);
    return true;
}

static bool handle_fw_chunk(App *app, const GetFwChunkRequest *request,
                            uint8_t *response, uint16_t response_max_length, uint16_t *response_length)
{
    if(!get_fw_chunk_response(response, response_length, response_max_length,
                              app->fw_path, request->fw_chunk_offset, request->fw_chunk_length)) {
        fprintf(stderr, "Failed to get fw chunk response\n");
        return false;
    }

    printf("GET_FW_CHUNK: offset=%u, length=%u\n", request->fw_chunk_offset, request->fw_chunk_length);
    return true;
}

bool app_handle_request(App *app, const uint8_t *req, uint16_t req_len,
                        uint8_t *resp, uint16_t resp_max, uint16_t *resp_len)
{
    if(!app || !req || !resp || !resp_len) return false;

    GetFwChunkRequest chunk_req;
    RequestCmd cmd;
    bool ok;

    if(parse_fw_version_info_request((uint8_t *)req, req_len)) {
        cmd = REQUEST_GET_FW_VERSION;
        ok = handle_fw_version(app, resp, resp_max, resp_len);
    } else if(parse_fw_chunk_request((uint8_t *)req, req_len, &chunk_req)) {
        cmd = REQUEST_GET_FW_CHUNK;
        ok = handle_fw_chunk(app, &chunk_req, resp, resp_max, resp_len);
    } else {
        fprintf(stderr, "Unknown request\n");
        cmd = REQUEST_UNKNOWN;
        ok = false;
    }

    if(ok) return true;
    return get_error_response(resp, resp_len, resp_max, cmd, RESPONSE_ERR);
}
