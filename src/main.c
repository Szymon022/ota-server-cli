#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>

#include "server.h"
#include "socket.h"

Server server;

void handle_sigint(int sig)
{
    fprintf(stdout, "SIGINT: closing server fd\n");
    close(server.fd);
    exit(-1);
}

int main() 
{
    struct sigaction sa;
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if(sigaction(SIGINT, &sa, NULL) == -1) {
        fprintf(stderr, "Failed to register SIGINT sigaction\n");
        exit(-1);
    }

    if(!server_init(&server, 8080)) {
        exit(-1);
    }

    printf("Server initialized\n");

    if(!server_listen(&server)) {
        perror("Failed to start listening for clients");
        exit(-1);
    }

    while(true) {
        printf("Server is listeing for connection\n");
        Client client;
        if(!server_accept(&server, &client)) {
            continue;
        }

        printf("Accepted connection fd=%d\n", client.fd);

        Socket socket;
        if(!socket_init(&socket, &server, &client)) {
            perror("Failed to create socket!");
            continue;
        }

        uint8_t *buffer;
        uint16_t buffer_length;
        SocketStatus status;

        while(true) {

            socket_receive(&socket);
            socket_tick_until_idle(&socket);
            socket_get_response(&socket, &buffer, &buffer_length, &status);

            if(status == SOCKET_STATUS_OK) {
                printf("[socket_receive]: SOCKET_STATUS_OK\n");
            } else if(status == SOCKET_STATUS_ERROR) {
                printf("[socket_receive]: SOCKET_STATUS_ERROR\n");
                continue;
            } else if(status == SOCKET_STATUS_CONNECTION_LOST) {
                printf("[socket_receive]: SOCKET_STATUS_CONNECTION_LOST\n");
                close(client.fd);
                break;
            } else {
                printf("[socket_receive]: unavailable\n");
                continue;
            }

            printf("Received %d bytes: %.*s\n", buffer_length, (int)buffer_length, buffer);

            socket_send(&socket, buffer, buffer_length);
            socket_tick_until_idle(&socket);

            if(socket.send_status == SOCKET_STATUS_OK) {
                printf("[socket_send]: SOCKET_STATUS_OK\n");
            } else if(socket.send_status == SOCKET_STATUS_ERROR) {
                printf("[socket_send]: SOCKET_STATUS_ERROR\n");
            } else if(socket.send_status == SOCKET_STATUS_CONNECTION_LOST) {
                printf("[socket_send]: SOCKET_STATUS_CONNECTION_LOST\n");
                close(client.fd);
                break;
            } else {
                printf("[socket_send]: unknown\n");
            }
        }
    }

    return 0;
}
