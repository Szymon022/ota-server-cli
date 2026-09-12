#include "socket.h"
#include "packet.h"
#include "packet_defs.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

static ssize_t _send(int fd, uint8_t *bytes, uint16_t length)
{
    if(!bytes || length == 0) return -1;

    ssize_t send_bytes;
    size_t total_send = 0;
    uint16_t send_offset = 0;
    do {
        uint8_t *bytes_ptr = bytes + send_offset;
        uint16_t send_length = length - send_offset;
        send_bytes = send(fd, bytes_ptr, send_length, MSG_NOSIGNAL);
        total_send += send_bytes; 
    } while(send_bytes > 0 && total_send < length);

    if(send_bytes < 0 || total_send != length) {
        return -1;
    }

    return total_send;
}

static ssize_t _read(int fd, uint8_t *bytes, uint16_t length) 
{
    if(!bytes || length == 0) return -1;

    ssize_t received_bytes;
    size_t total_received = 0;
    do {
        uint8_t *buffer_ptr = bytes + total_received;
        ssize_t read_size = length - total_received;
        received_bytes = recv(fd, buffer_ptr, read_size, MSG_NOSIGNAL);
        total_received += received_bytes;
    } while(received_bytes > 0 && total_received < length);

    if(received_bytes < 0 || total_received != length) {
        return -1;
    }

    return total_received;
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

static void send_status_packet(Socket *socket, PacketType type, uint8_t sequence_number, SocketState on_error, SocketState on_success) 
{
    Packet resend_packet;
    if(!packet_create_status(&resend_packet, type, sequence_number)) {
        socket->state = on_error;
        return;
    }

    if(!packet_to_bytes(&resend_packet, socket->send_buffer, MAX_BUFFER_LENGTH, &socket->send_length)) {
        socket->state = on_error;
        return;
    }

    ssize_t send_bytes = _send(socket->client_fd, socket->send_buffer, socket->send_length);

    if(send_bytes < 0) {
        perror("[send_status_packet]: send error");
        socket->state = on_error;
        return;
    }

    socket->state = on_success;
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
            ssize_t send_bytes = _send(socket->client_fd, socket->send_buffer, socket->send_length);
            if(send_bytes < 0) {
                perror("[SOCKET_SENDING]: send error");
                socket->state = SOCKET_IDLE;
            } else {
                socket->state = SOCKET_RECEIVING_STATUS;
            }
            break;
        }
        case SOCKET_RECEIVING_STATUS:
        {
            size_t total_received = 0;
            uint8_t recv_buffer[512];
            ssize_t received_bytes = _read(socket->client_fd, recv_buffer, sizeof(recv_buffer));
            if(received_bytes < 0) {
                perror("[SOCKET_RECEIVING_STATUS]: _read error");
                socket->state = SOCKET_IDLE;
                return;
            }

            if(!packet_from_bytes(recv_buffer, total_received, &socket->received_packet)) {
                perror("[SOCKET_RECEIVING_STATUS]: packet_from_bytes error");
                socket->state = SOCKET_IDLE;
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
            } else {
                // server ACK some other packet. Ignore it, and receive status again
                socket->state = SOCKET_RECEIVING_STATUS;
            }
            break;
        }
        case SOCKET_RECEIVING:
        {
            uint8_t recv_buffer[512];
            ssize_t received_bytes = _read(socket->client_fd, recv_buffer, sizeof(recv_buffer));
            if(received_bytes < 0) {
                perror("[SOCKET_RECEIVING]: recv error");
                socket->state = SOCKET_IDLE;
                return;
            }

            if(!packet_from_bytes(recv_buffer, received_bytes, &socket->received_packet)) {
                perror("[SOCKET_RECEIVING]: packet_from_bytes error");
                socket->state = SOCKET_IDLE;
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
                send_status_packet(socket, RESEND, 0, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_RECEIVING);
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
                send_status_packet(socket, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_RECEIVING);
                break;
            }

            // Got the packet we wanted - send ack with received sequence number
            socket->last_received_sequence_number = packet->sequence_number;
            send_status_packet(socket, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_IDLE);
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
        return SOCKET_TASK_REJECTED;
    }

    if(!packet_to_bytes(&packet, socket->send_buffer, MAX_BUFFER_LENGTH, &socket->send_length)) {
        return SOCKET_TASK_REJECTED;
    }

    socket->resend_counter = 0;
    socket->last_send_sequence_number = socket->sequence_number++;

    socket->state = SOCKET_SENDING;
    return SOCKET_TASK_STARTED;
}

SocketTaskStatus socket_receive(Socket *socket)
{
    if(!socket || !socket_is_connected(socket)) return SOCKET_TASK_REJECTED;
    if(socket->state != SOCKET_IDLE) {
        return SOCKET_TASK_BUSY;
    }

    socket->state = SOCKET_RECEIVING;
    return SOCKET_TASK_STARTED;
}
