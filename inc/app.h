#ifndef APP_H
#define APP_H

#include "firmware.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char *fw0_path;
    char *fw1_path;
    uint32_t fw_version;
} App;

void app_init(App *app, char *fw0_path, char *fw1_path, uint32_t fw_version);
bool app_handle_request(App *app, const uint8_t *request_bytes, uint16_t request_length, 
                        uint8_t *response, uint16_t max_response_length, uint16_t *response_length);

#endif // APP_H
