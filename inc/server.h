#ifndef SERVER_H
#define SERVER_H

#include "server_defs.h"
#include "stdbool.h"
#include <stdint.h>
#include <stdio.h>

bool server_init(Server *server, int port);
bool server_listen(const Server *server);
bool server_accept(const Server *server, Client *client);

ssize_t server_send(const int client_fd, uint8_t *data, uint16_t length, IOStatus *status);
ssize_t server_recv(const int client_fd, uint8_t *data, uint16_t length, IOStatus *status);

#endif // SERVER_H
