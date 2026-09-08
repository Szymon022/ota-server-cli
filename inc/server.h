#ifndef SERVER_H
#define SERVER_H

#include "server_defs.h"
#include "stdbool.h"
#include <stdint.h>

bool server_init(Server *server, int port);
bool server_listen(const Server *server);
bool server_accept(const Server *server, Client *client);

bool server_send(Client *client, uint8_t *buffer, uint16_t length);
bool server_receive(Client *client, uint8_t *buffer, uint16_t length, uint16_t *actual_length);

#endif // SERVER_H
