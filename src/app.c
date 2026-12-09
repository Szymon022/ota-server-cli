#include "app.h"
#include "request.h"
#include <stdint.h>
#include "firmware.h"
#include "log.h"

#define LOG_TAG "REQUEST_HANDLER"

void app_init(App *app, char *fw0_path, char *fw1_path, uint32_t fw_version)
{
    if(!app || !fw0_path || !fw1_path) return;
    app->fw0_path = fw0_path;
    app->fw1_path = fw1_path;
    app->fw_version = fw_version;
}

static bool handle_fw_version(App *app, uint8_t app_bank, uint8_t *response, uint16_t response_max_length, uint16_t *response_length)
{
    uint32_t fw_size;
    uint32_t fw_crc32;
    char *fw_path = app_bank == 0 ? app->fw0_path : app->fw1_path;

    if(!fw_get_metadata(fw_path, &fw_size, &fw_crc32)) {
        LOG_E("Failed to get fw metadata\n");
        return false;
    }

    if(!get_fw_version_info_response(response, response_length, response_max_length, app->fw_version, fw_size, fw_crc32)) {
        LOG_E("Failed to create fw metadata response\n");
        return false;
    }

    LOG_D("GET_FW_VERSION_RESPONSE(version=%u, size=%u bytes, crc32=%08X, app_bank=%d)\n", app->fw_version, fw_size, fw_crc32, app_bank);
    return true;
}

static bool handle_fw_chunk(App *app, const GetFwChunkRequest *request,
                            uint8_t *response, uint16_t response_max_length, uint16_t *response_length)
{
    char *fw_path = request->app_bank == 0 ? app->fw0_path : app->fw1_path;

    if(!get_fw_chunk_response(response, response_length, response_max_length,
                                fw_path, request->fw_chunk_offset, request->fw_chunk_length)) {
        LOG_E("Failed to get fw chunk response\n");
        return false;
    }

    LOG_D("GET_FW_CHUNK_RESPONSE(offset=%u, length=%u, app_bank=%d)\n", request->fw_chunk_offset, request->fw_chunk_length, request->app_bank);
    return true;
}

bool app_handle_request(App *app, const uint8_t *request, uint16_t request_length,
                        uint8_t *response, uint16_t response_max_length, uint16_t *response_length)
{
    if(!app || !request || !response || !response_length) return false;

    GetFwChunkRequest chunk_request;
    RequestCmd cmd;
    bool ok;
    uint8_t app_bank = 0;
    if(parse_fw_version_info_request((uint8_t *)request, request_length, &app_bank)) {
        LOG_D("Got GET_FW_VERSION request(app_bank=%d)\n", app_bank);
        cmd = REQUEST_GET_FW_VERSION;
        ok = handle_fw_version(app, app_bank, response, response_max_length, response_length);
    } else if(parse_fw_chunk_request((uint8_t *)request, request_length, &chunk_request)) {
        LOG_D("Get GET_FW_CHUNK(offset=%d, length=%d, app_bank=%d) request.\n", 
                chunk_request.fw_chunk_offset, chunk_request.fw_chunk_length, chunk_request.app_bank);
        cmd = REQUEST_GET_FW_CHUNK;
        ok = handle_fw_chunk(app, &chunk_request, response, response_max_length, response_length);
    } else {
        LOG_E("Unknown request\n");
        cmd = REQUEST_UNKNOWN;
        ok = false;
    }

    if(ok) return true;
    LOG_E("Error response\n");
    return get_error_response(response, response_length, response_max_length, cmd, RESPONSE_ERR);
}
