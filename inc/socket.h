#ifndef SOCKET_CLIENT_H
#define SOCKET_CLIENT_H

#include "packet_defs.h"
#include "server_defs.h"
#include <stdbool.h>
#include <stdint.h>

#define MAX_BUFFER_LENGTH (2*1024U)
#define MAX_RESEND_COUNT 5

typedef enum {
    SOCKET_IDLE,
    SOCKET_SENDING,
    SOCKET_RECEIVING_STATUS,
    SOCKET_PROCESSING_STATUS,
    SOCKET_RECEIVING,
    SOCKET_PROCESSING_RECEIVED_PACKET,
    SOCKET_ERROR
} SocketState;

typedef enum {
    SOCKET_DISCONNECTED,
    SOCKET_CONNECTED,
} SocketConnectionState;

typedef enum {
    SOCKET_TASK_STARTED,
    SOCKET_TASK_BUSY,
    SOCKET_TASK_REJECTED
} SocketTaskStatus;

typedef enum {
    SOCKET_STATUS_OK,
    SOCKET_STATUS_ERROR,
    SOCKET_STATUS_CONNECTION_LOST,
    SOCKET_STATUS_UNAVAILABLE,
} SocketStatus;

typedef struct {
    int fd;
    int client_fd;

    uint8_t sequence_number;
    int16_t last_send_sequence_number;
    int16_t last_received_sequence_number;

    uint8_t send_buffer[MAX_BUFFER_LENGTH];
    uint16_t send_length;
    Packet send_packet;
    SocketStatus send_status;

    uint8_t status_buffer[32];
    uint16_t status_length;

    uint8_t response_buffer[MAX_BUFFER_LENGTH];
    uint16_t response_length;

    Packet received_packet;
    bool response_cached;
    SocketStatus response_status;
    uint8_t resend_counter;

    SocketConnectionState connection_state;
    SocketState state;
} Socket;

bool socket_init(Socket *socket, Server *server, Client *client);
void socket_tick_until_idle(Socket *socket);
void socket_tick(Socket *socket);

bool socket_is_connected(const Socket *socket);

SocketTaskStatus socket_send(Socket *socket, uint8_t *data, uint16_t length);
SocketTaskStatus socket_receive(Socket *socket);

bool socket_get_response(Socket *socket, uint8_t **data, uint16_t *length, SocketStatus *status);

#endif // SOCKET_CLIENT_H
