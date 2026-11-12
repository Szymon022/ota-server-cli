#include "connection.h"
#include "app.h"
#include "utils.h"

bool connection_write(void *context, const uint8_t *bytes, uint16_t length)
{
    Connection *connection = context;
    return client_write(&connection->client, bytes, length) == IO_OK;
}

void connection_on_data(void *context, const uint8_t *request_bytes, uint16_t request_length)
{
    Connection *connection = context;
    uint8_t response[2048];
    uint16_t response_length;

    if(app_handle_request(&connection->app, request_bytes, request_length, response, sizeof(response), &response_length)) {
        session_send(&connection->session, response, response_length, now_ms());
    }
}

void connection_on_send_done(void *context, SessionSendResult result)
{
    Connection *connection = context;
    if(result == SESSION_SEND_TIMEOUT) {
        connection->is_dead = true;
    }
}
