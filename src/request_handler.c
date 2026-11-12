#include "request_handler.h"
#include "request.h"
#include <stdint.h>

bool handle_request(const uint8_t *request_bytes, uint16_t request_length, uint8_t *response, uint16_t max_response_length, uint16_t *response_length)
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
