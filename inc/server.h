#ifndef SERVER_H
#define SERVER_H

#include "server_defs.h"
#include "client.h"
#include "stdbool.h"
#include <stdint.h>

bool server_init(Server *server, const char *port, const char *cert_path, const char *key_path);
bool server_listen(Server *server);
bool server_accept(const Server *server, Client *client);

#endif // SERVER_H
