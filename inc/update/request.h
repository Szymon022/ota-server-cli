#ifndef UPDATE_REQUEST_H
#define UPDATE_REQUEST_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    REQUEST_GET_FW_VERSION,
    REQUEST_GET_FW_CHUNK,
    REQUEST_UNKNOWN
} RequestCmd;

typedef enum {
    RESPONSE_OK,
    RESPONSE_ERR
} RequestStatusCode;

typedef struct {
    uint16_t fw_chunk_length;
    uint32_t fw_chunk_offset;
    uint8_t app_bank;
} GetFwChunkRequest;

bool parse_fw_version_info_request(uint8_t *buffer, uint16_t length, uint8_t *app_bank);
bool parse_fw_chunk_request(uint8_t *buffer, uint16_t length, GetFwChunkRequest *request);

bool get_fw_version_info_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, uint32_t version, uint32_t total_size, uint32_t crc32);
bool get_fw_chunk_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, char *fw_path, uint32_t offset, uint16_t chunk_size);

bool get_error_response(uint8_t *buffer, uint16_t *length, uint16_t max_length, RequestCmd cmd, RequestStatusCode status);

#endif //UPDATE_REQUEST_H
