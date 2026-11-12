#include "server.h"
#include "server_defs.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdlib.h>
#include <stdbool.h>
#include <unistd.h>
#include <error.h>
#include "log.h"

#define LOG_TAG "SERVER"

bool server_init(Server *server, int port) 
{
    if(!server || port <= 0) return false;

    int server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if(server_socket < 0) {
        LOG_E("Failed to create server socket!\n");
        return false;
    }

    int opt = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        LOG_E("Failed to set SO_REUSEADDR\n");
        return false;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(8080);
    address.sin_addr.s_addr = INADDR_ANY;

    if(bind(server_socket, (struct sockaddr *)&address, sizeof(address)) < 0) {
        LOG_E("Failed to assing server an address\n");
        return false;
    }

    server->fd = server_socket;

    return true;
}

bool server_listen(const Server *server)
{
    if(!server) return false;

    if(listen(server->fd, CONNECTION_QUEUE_MAX_SIZE) < 0) {
        LOG_E("Failed to start server listen\n");
        return false;
    }

    return true;
}

bool server_accept(const Server *server, Client *client)
{
    if(!server || !client) return false;

    int client_fd = accept(server->fd, NULL, NULL);
    if(client_fd < 0) {
        LOG_E("Failed to accept connection\n");
        return false;
    }

    int flag = 1;
    if(setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, (char *)&flag, sizeof(int))) {
        LOG_E("Failed to disable TCP_NODELAY\n");
        close(client_fd);
        return false;
    }

    client->fd = client_fd;
    return true;
}
