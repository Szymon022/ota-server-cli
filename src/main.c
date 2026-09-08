#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>

#include "server.h"

int main() 
{
    Server server;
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

        uint8_t buffer[4096];
        while(true) {

            ssize_t received_length = recv(client.fd, buffer, sizeof(buffer), 0);
            if(received_length < 0) {
                perror("Error while receiving data");
                close(client.fd);
                break;
            } else if(received_length == 0) {
                printf("Client fd=%d closed connection\n", client.fd);
                close(client.fd);
                break;
            }

            printf("Received %ld bytes: %.*s", received_length, (int)received_length, buffer);

            ssize_t send_bytes = send(client.fd, buffer, received_length, 0);
            if(send_bytes < 0) {
                perror("Error while sending data back");
                close(client.fd);
                break;
            } else if(send_bytes == 0) {
                printf("Client fd=%d closed connection\n", client.fd);
                close(client.fd);
                break;
            }

            printf("Sent %ld bytes: %.*s", received_length, (int)received_length, buffer);
        }
    }

    return 0;
}
