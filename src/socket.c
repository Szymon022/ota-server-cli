#include "socket.h"
#include "packet.h"
#include "packet_defs.h"
#include "server.h"
#include "server_defs.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

static SocketStatus io_to_socket_status(IOStatus status)
{
    switch (status) {
        case IO_ERROR: return SOCKET_STATUS_ERROR;
        case IO_DISCONNECTED: return SOCKET_STATUS_CONNECTION_LOST;
        case IO_SUCCESS: return SOCKET_STATUS_OK;
        default: return SOCKET_STATUS_UNAVAILABLE;
    }
}

static bool _send(Socket *socket, uint8_t *bytes, uint16_t length, IOStatus *status)
{
    if(!socket || !bytes || length == 0) return -1;

    IOStatus s;
    server_send(socket->client_fd, bytes, length, &s);

    if(status) {
        *status = s;
    }

    if(s == IO_DISCONNECTED) {
        socket->connection_state = SOCKET_DISCONNECTED;
        return false;
    } else if(s == IO_ERROR) {
        return false;
    } else {
        return true;
    }
}

static bool _read(Socket *socket, uint8_t *bytes, uint16_t length, uint16_t *received_length, IOStatus *status) 
{
    if(!socket || !bytes || length == 0) return -1;

    IOStatus s;
    ssize_t received = server_recv(socket->client_fd, bytes, length, &s);

    if(status) {
        *status = s;
    }

    if(received_length) {
        *received_length = received;
    }

    if(s == IO_DISCONNECTED) {
        socket->connection_state = SOCKET_DISCONNECTED;
        return false;
    } else if(s == IO_ERROR) {
        return false;
    } else {
        return true;
    }
}

bool socket_init(Socket *socket, Server *server, Client *client)
{
    if(!socket) return false;

    socket->fd = server->fd;
    socket->client_fd = client->fd;

    socket->sequence_number = 0;
    socket->last_received_sequence_number = -1;
    socket->last_send_sequence_number = -1;
    socket->send_length = 0;
    memset(&socket->received_packet, 0, sizeof(socket->received_packet));

    socket->resend_counter = 0;
    socket->state = SOCKET_IDLE;
    socket->connection_state = SOCKET_CONNECTED;

    return true;
}

static bool send_status_packet(Socket *socket, PacketType type, uint8_t sequence_number, SocketState on_error, SocketState on_success) 
{
    Packet resend_packet;
    if(!packet_create_status(&resend_packet, type, sequence_number)) {
        socket->state = on_error;
        return false;
    }

    if(!packet_to_bytes(&resend_packet, socket->send_buffer, MAX_BUFFER_LENGTH, &socket->send_length)) {
        socket->state = on_error;
        return false;
    }

    if(!server_send(socket->client_fd, socket->send_buffer, socket->send_length, NULL)) {
        perror("[send_status_packet]: send error");
        socket->state = on_error;
        return false;
    } else {
        socket->state = on_success;
        return true;
    }
}

void socket_tick(Socket *socket)
{
    if(!socket || !socket_is_connected(socket)) return;

    switch (socket->state) {
        case SOCKET_IDLE:
            break;
        case SOCKET_ERROR:
            break;

        case SOCKET_SENDING:
        {
            IOStatus status;
            if(!_send(socket, socket->send_buffer, socket->send_length, &status)) {
                perror("[SOCKET_SENDING]: send error");
                socket->state = SOCKET_IDLE;
                socket->send_status = io_to_socket_status(status);
            } else {
                socket->state = SOCKET_RECEIVING_STATUS;
            }
            break;
        }
        case SOCKET_RECEIVING_STATUS:
        {
            uint8_t recv_buffer[512];
            uint16_t total_received;
            IOStatus status;
            if(!_read(socket, recv_buffer, sizeof(recv_buffer), &total_received, &status)) {
                perror("[SOCKET_RECEIVING_STATUS]: _read error");
                socket->state = SOCKET_IDLE;
                socket->send_status = io_to_socket_status(status);
                return;
            } 

            if(!packet_from_bytes(recv_buffer, total_received, &socket->received_packet)) {
                perror("[SOCKET_RECEIVING_STATUS]: packet_from_bytes error");
                socket->state = SOCKET_IDLE;
                socket->send_status = SOCKET_STATUS_ERROR;
                return;
            }

            socket->state = SOCKET_PROCESSING_STATUS;

            break;
        }
        case SOCKET_PROCESSING_STATUS:
        {
            Packet *packet = &socket->received_packet;
            bool is_crc_valid = packet_verify_crc(packet);

            if(!is_crc_valid || (is_crc_valid && packet->type == RESEND)) {
                if(socket->resend_counter > MAX_RESEND_COUNT) {
                    perror("[SOCKET_PROCESSING_STATUS]: exceeded MAX_RESEND_COUNT");
                    socket->state = SOCKET_IDLE;
                    socket->send_status = SOCKET_STATUS_ERROR;
                    return;
                }

                socket->state = SOCKET_SENDING;
                socket->resend_counter++;
                break;
            } 

            if(packet->type != ACK) {
                // At this stage the only valid server reponse is ACK. RESEND was handled above.
                // Give server a chance to send valid packet status
                socket->state = SOCKET_RECEIVING_STATUS;
                break;
            }

            if(packet->sequence_number == socket->last_send_sequence_number) {
                // server ACK what we send. Transition to idle 
                socket->state = SOCKET_IDLE;
                socket->send_status = SOCKET_STATUS_OK;
            } else {
                // server ACK some other packet. Ignore it, and receive status again
                socket->state = SOCKET_RECEIVING_STATUS;
            }
            break;
        }
        case SOCKET_RECEIVING:
        {
            uint8_t recv_buffer[512];
            uint16_t received_bytes;
            IOStatus status;
            if(!_read(socket, recv_buffer, sizeof(recv_buffer), &received_bytes, &status)) {
                perror("[SOCKET_RECEIVING]: recv error");
                socket->state = SOCKET_IDLE;
                socket->response_status = io_to_socket_status(status);
                return;
            }

            if(!packet_from_bytes(recv_buffer, received_bytes, &socket->received_packet)) {
                perror("[SOCKET_RECEIVING]: packet_from_bytes error");
                socket->state = SOCKET_IDLE;
                socket->response_status = SOCKET_STATUS_ERROR;
                return;
            }

            socket->state = SOCKET_PROCESSING_RECEIVED_PACKET;

            break;
        }
        case SOCKET_PROCESSING_RECEIVED_PACKET:
        {
            Packet *packet = &socket->received_packet;
            if(!packet_verify_crc(packet)) {
                perror("[SOCKET_PROCESSING_RECEIVED_PACKET]: failed to verify packet crc");
                if(!send_status_packet(socket, RESEND, 0, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_RECEIVING)) {
                    socket->response_status = SOCKET_STATUS_ERROR;
                }
                break;
            } 

            if(packet->type != DATA) {
                // At this point only DATA and CMD are valid, but ONLY DATA is supported by now.
                // Transition to RECEIVE to have a chance of receiving valid packet.
                perror("[SOCKET_PROCESSING_RECEIVED_PACKET]: invalid packet type, transitioning to SOCKET_RECEIVING");
                socket->state = SOCKET_RECEIVING;
                break;
            }

            // Hadling reception of old packet: server didn't get last ACK - resend it with exact same sequence number.
            if(packet->sequence_number == socket->last_received_sequence_number) {
                if(!send_status_packet(socket, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_RECEIVING)) {
                    socket->response_status = SOCKET_STATUS_ERROR;
                }
                break;
            }

            // Got the packet we wanted - send ack with received sequence number
            socket->last_received_sequence_number = packet->sequence_number;
            if(!send_status_packet(socket, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_IDLE)) {
                socket->response_status = SOCKET_STATUS_ERROR;
            } else {
                socket->response_status = SOCKET_STATUS_OK;
            }
            break;
        }
    }
}

bool socket_is_connected(const Socket *socket)
{
    if(!socket) return false;

    return socket->connection_state == SOCKET_CONNECTED;
}

SocketTaskStatus socket_send(Socket *socket, uint8_t *data, uint16_t length)
{
    if(!socket || !data || length == 0 || !socket_is_connected(socket)) return SOCKET_TASK_REJECTED;
    if(socket->state != SOCKET_IDLE) {
        return SOCKET_TASK_BUSY;
    }


    Packet packet;
    if(!packet_create_data(&packet, data, length, socket->sequence_number)) {
        socket->send_status = SOCKET_STATUS_ERROR;
        return SOCKET_TASK_REJECTED;
    }

    if(!packet_to_bytes(&packet, socket->send_buffer, MAX_BUFFER_LENGTH, &socket->send_length)) {
        socket->send_status = SOCKET_STATUS_ERROR;
        return SOCKET_TASK_REJECTED;
    }

    socket->resend_counter = 0;
    socket->last_send_sequence_number = socket->sequence_number++;

    socket->state = SOCKET_SENDING;
    socket->send_status = SOCKET_STATUS_UNAVAILABLE;
    return SOCKET_TASK_STARTED;
}

SocketTaskStatus socket_receive(Socket *socket)
{
    if(!socket || !socket_is_connected(socket)) return SOCKET_TASK_REJECTED;
    if(socket->state != SOCKET_IDLE) {
        return SOCKET_TASK_BUSY;
    }

    socket->state = SOCKET_RECEIVING;
    socket->response_status = SOCKET_STATUS_UNAVAILABLE;
    return SOCKET_TASK_STARTED;
}
