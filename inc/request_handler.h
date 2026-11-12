#ifndef REQUEST_HANDLER_H
#define REQUEST_HANDLER_H

#include <stdbool.h>
#include <stdint.h>

bool handle_request(const uint8_t *request_bytes, uint16_t request_length, uint8_t *response, uint16_t max_response_length, uint16_t *response_length);

#endif // REQUEST_HANDLER_H
