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
#include <errno.h>
#include "packet.h"

bool server_init(Server *server, int port) 
{
    if(!server || port <= 0) return false;

    int server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if(server_socket < 0) {
        perror("Failed to create server socket!");
        return false;
    }

    int opt = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("Failed to set SO_REUSEADDR");
        return false;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(8080);
    address.sin_addr.s_addr = INADDR_ANY;

    if(bind(server_socket, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("Failed to assing server an address");
        return false;
    }

    server->fd = server_socket;

    return true;
}

bool server_listen(const Server *server)
{
    if(!server) return false;

    if(listen(server->fd, CONNECTION_QUEUE_MAX_SIZE) < 0) {
        perror("Failed to start server listen");
        return false;
    }

    return true;
}

bool server_accept(const Server *server, Client *client)
{
    if(!server || !client) return false;

    int client_fd = accept(server->fd, NULL, NULL);
    if(client_fd < 0) {
        perror("Failed to accept connection");
        return false;
    }

    int flag = 1;
    if(setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, (char *)&flag, sizeof(int))) {
        perror("Failed to disable TCP_NODELAY");
        close(client_fd);
        return false;
    }

    client->fd = client_fd;
    return true;
}

ssize_t server_send(const int client_fd, uint8_t *data, uint16_t length, IOStatus *status)
{
    if(!data|| length == 0) {
        if(status) *status = IO_ERROR;
        return -1;
    }

    ssize_t send_bytes;
    size_t total_send = 0;
    do {
        uint8_t *data_ptr = data + total_send;
        uint16_t send_length = length - total_send;
        send_bytes = send(client_fd, data_ptr, send_length, MSG_NOSIGNAL);
        total_send += send_bytes; 
    } while(send_bytes > 0 && total_send < length);

    if(send_bytes < 0) {
        IOStatus tmp_status;
        if(errno == EPIPE || errno == ECONNRESET) {
            tmp_status = IO_DISCONNECTED;
        } else {
            tmp_status = IO_ERROR;
        }

        if(status) {
            *status = tmp_status;
        }

        return -1;
    }

    if(status) {
        *status = IO_SUCCESS;
    }

    return total_send;
}

ssize_t server_recv_until(const int client_fd, uint8_t *data, uint16_t length, IOStatus *status, bool (*until)(uint8_t *data, uint16_t length))
{
    if(!data || length == 0) {
        if(status) *status = IO_ERROR;
        return -1;
    }

    ssize_t received_bytes;
    size_t total_received = 0;

    bool read_until_satisfied = false;
    do {
        uint8_t *buffer_ptr = data + total_received;
        received_bytes = recv(client_fd, buffer_ptr, 1, 0);

        if(received_bytes <= 0) break;
        total_received += received_bytes;

        read_until_satisfied = until(data, total_received);
    } while(total_received < length && !read_until_satisfied);

    if(received_bytes == 0) {
        if(status) *status = IO_DISCONNECTED;
        return total_received;
    }

    if(received_bytes < 0) {
        if(status) {
            *status = errno == ECONNRESET ? IO_DISCONNECTED : IO_ERROR; 
        }
        return -1;
    }

    if(status) {
        *status = read_until_satisfied ? IO_SUCCESS : IO_ERROR;
    }

    return total_received;
}
