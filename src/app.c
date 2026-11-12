#include "app.h"
#include "request.h"
#include <stdint.h>

void app_init(App *app, char *fw_path, uint32_t fw_version)
{
    if(!app || !fw_path) return;
    app->fw_path = fw_path;
    app->fw_version = fw_version;
}

bool app_handle_request(App *app, const uint8_t *request_bytes, uint16_t request_length, 
                        uint8_t *response, uint16_t max_response_length, uint16_t *response_length)
{
    if(!request_bytes || request_length == 0 || !response || max_response_length == 0) return false;

    if(parse_fw_version_info_request((uint8_t *)request_bytes, request_length)) {
        return true;
    }

    GetFwChunkRequest request = {0};
    if(parse_fw_chunk_request((uint8_t *)request_bytes, request_length, &request)) {
        return true;
    }

    get_error_response(response, response_length, max_response_length, REQUEST_UNKNOWN, RESPONSE_ERR);
    return true;
}
