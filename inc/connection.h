#ifndef CONNECTION_H
#define CONNECTION_H

#include <stdbool.h>
#include <stdint.h>
#include "app.h"
#include "framer.h"
#include "session.h"
#include "client.h"

typedef struct {
    Client client;    
    Framer framer;
    Session session;
    App *app;
    bool is_dead;
} Connection;

bool connection_write(void *context, const uint8_t *bytes, uint16_t length);
void connection_on_data(void *context, const uint8_t *request_bytes, uint16_t request_length);
void connection_on_send_done(void *context, SessionSendResult result);

#endif //CONNECTION_H

