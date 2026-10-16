#include "socket.h"
#include "crc.h"
#include "packet.h"
#include "packet_defs.h"
#include "server.h"
#include "server_defs.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#define error(msg) fprintf(stderr, (msg))
#define info(msg) fprintf(stdout, (msg))

static inline char *packet_type_str(Packet *packet)
{
    switch(packet->type) {
        case ACK: return "ACK";
        case RESEND: return "RESEND";
        case DATA: return "DATA";
        default: return "UNDEFINED";
    }
}

static inline void print_packet(Packet *packet)
{
    printf("Packet[%d, type=%s, seq=%d, len=%d, payload=|%.*s|, crc=%d]\n", packet->sync_bytes, packet_type_str(packet), packet->sequence_number, packet->length, packet->length, packet->data, packet->crc);
}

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
        error("_send: SOCKET_DISCONNECTED\n");
        return false;
    } else if(s == IO_ERROR) {
        return false;
    } else {
        return true;
    }
}

static bool until_packet_parsed(uint8_t *bytes, uint16_t length)
{
    if(!bytes) return false;

    Packet packet;
    return packet_from_bytes(bytes, length, &packet);
}

static bool _read(Socket *socket, uint8_t *bytes, uint16_t length, uint16_t *received_length, IOStatus *status) 
{
    if(!socket || !bytes || length == 0) return -1;

    IOStatus s;
    ssize_t received = server_recv_until(socket->client_fd, bytes, length, &s, until_packet_parsed);

    if(status) {
        *status = s;
    }

    if(received_length) {
        *received_length = received;
    }

    if(s == IO_DISCONNECTED) {
        socket->connection_state = SOCKET_DISCONNECTED;
        error("_read: SOCKET_DISCONNECTED\n");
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
    socket->response_length = 0;
    memset(&socket->received_packet, 0, sizeof(socket->received_packet));

    socket->status_length = 0;

    socket->resend_counter = 0;
    socket->response_cached = false;
    socket->state = SOCKET_IDLE;
    socket->connection_state = SOCKET_CONNECTED;

    return true;
}

static bool send_status_packet(Socket *socket, PacketType type, uint8_t sequence_number, SocketState on_error, SocketState on_success) 
{
    Packet status_packet;
    if(!packet_create_status(&status_packet, type, sequence_number)) {
        socket->state = on_error;
        return false;
    }

    if(!packet_to_bytes(&status_packet, socket->status_buffer, sizeof(socket->status_buffer), &socket->status_length)) {
        socket->state = on_error;
        return false;
    }

    
    IOStatus s;
    if(!server_send(socket->client_fd, socket->status_buffer, socket->status_length, &s)) {
        socket->state = on_error;
        return false;
    } else {
        socket->state = on_success;
        printf("Send: ");
        print_packet(&status_packet);
        return true;
    }
}

void socket_tick_until_idle(Socket *socket)
{
    while(socket->state != SOCKET_IDLE) {
        socket_tick(socket);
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
                error("SOCKET_SENDING: send error\n");
                socket->state = SOCKET_IDLE;
                socket->send_status = io_to_socket_status(status);
            } else {
                socket->state = SOCKET_RECEIVING_STATUS;
                printf("Send: ");
                print_packet(&socket->send_packet);
            }
            break;
        }
        case SOCKET_RECEIVING_STATUS:
        {
            IOStatus status;
            if(!_read(socket, socket->response_buffer, MAX_BUFFER_LENGTH, &socket->response_length, &status)) {
                error("SOCKET_RECEIVING_STATUS: _read error\n");
                socket->state = SOCKET_IDLE;
                socket->send_status = io_to_socket_status(status);
                return;
            } 

            if(!packet_from_bytes(socket->response_buffer, socket->response_length, &socket->received_packet)) {
                error("SOCKET_RECEIVING_STATUS: packet_from_bytes error\n");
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
            printf("Received: ");
            print_packet(packet);

            bool is_crc_valid = packet_verify_crc(packet);

            if(!is_crc_valid || (is_crc_valid && packet->type == RESEND)) {
                if(socket->resend_counter >= MAX_RESEND_COUNT) {
                    error("SOCKET_PROCESSING_STATUS: exceeded MAX_RESEND_COUNT\n");
                    socket->state = SOCKET_IDLE;
                    socket->send_status = SOCKET_STATUS_ERROR;
                    return;
                }

                info("SOCKET_PROCESSING_STATUS: resending packet\n");
                socket->state = SOCKET_SENDING;
                socket->resend_counter++;
                break;
            } 

            if(packet->type != ACK) {
                // At this stage the only valid client response is ACK. RESEND was handled above.
                // Give client a chance to send valid packet status
                // But there might be a situation that client send DATA packet already. We assume that ACK was lost and send was successfull. DATA is valid there.
                if(packet->type == DATA) {
                    socket->send_status = SOCKET_STATUS_OK;

                    if(packet->sequence_number == socket->last_received_sequence_number) {
                        info("SOCKET_PROCESSING_STATUS: received old DATA packet. Sending ACK to clear state\n");
                        // Client resent old data. Send ACK and clear state.
                        send_status_packet(socket, ACK, packet->sequence_number, /*on_error=*/SOCKET_IDLE, /*on_success=*/SOCKET_IDLE);
                    } else {
                        info("SOCKET_PROCESSING_STATUS: received new DATA packet. Caching the result and sending ACK\n");
                        // Client sent new data! Process it immediately.
                        socket->last_received_sequence_number = packet->sequence_number;
                        send_status_packet(socket, ACK, packet->sequence_number, /*on_error=*/SOCKET_IDLE, /*on_success=*/SOCKET_IDLE);
                        socket->response_status = SOCKET_STATUS_OK;
                        socket->response_cached = true;
                    }

                    break;
                }
                error("SOCKET_PROCESSING_STATUS: received non-ack and non-data packet, transitioning to SOCKET_RECEIVING_STATUS\n");
                socket->state = SOCKET_RECEIVING_STATUS;
                break;
            }

            if(packet->sequence_number == socket->last_send_sequence_number) {
                // client ACK what we send. Transition to idle 
                info("SOCKET_PROCESSING_STATUS: client ACKed the packed\n");
                socket->state = SOCKET_IDLE;
                socket->send_status = SOCKET_STATUS_OK;
            } else {
                // server ACK some other packet. Ignore it, and receive status again
                error("SOCKET_PROCESSING_STATUS: client ACKed some other packet, transitioning to SOCKET_RECEIVING_STATUS\n");
                socket->state = SOCKET_RECEIVING_STATUS;
            }
            break;
        }
        case SOCKET_RECEIVING:
        {
            IOStatus status;
            if(!_read(socket, socket->response_buffer, MAX_BUFFER_LENGTH, &socket->response_length, &status)) {
                error("SOCKET_RECEIVING: read error\n");
                socket->state = SOCKET_IDLE;
                socket->response_status = io_to_socket_status(status);
                return;
            }

            if(!packet_from_bytes(socket->response_buffer, socket->response_length, &socket->received_packet)) {
                error("SOCKET_RECEIVING: packet_from_bytes error\n");
                socket->state = SOCKET_IDLE;
                socket->response_status = SOCKET_STATUS_ERROR;
                return;
            }

            printf("Received: ");
            print_packet(&socket->received_packet);

            socket->state = SOCKET_PROCESSING_RECEIVED_PACKET;

            break;
        }
        case SOCKET_PROCESSING_RECEIVED_PACKET:
        {
            Packet *packet = &socket->received_packet;

            if(!packet_verify_crc(packet)) {
                error("SOCKET_PROCESSING_RECEIVED_PACKET: failed to verify packet crc\n");
                if(!send_status_packet(socket, RESEND, 0, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_RECEIVING)) {
                    error("SOCKET_PROCESSING_RECEIVED_PACKET: failed to send RESEND packet\n");
                    socket->response_status = SOCKET_STATUS_ERROR;
                }
                break;
            } 

            if(packet->type != DATA) {
                // At this point only DATA and CMD are valid, but ONLY DATA is supported by now.
                // Transition to RECEIVE to have a chance of receiving valid packet.
                error("SOCKET_PROCESSING_RECEIVED_PACKET: invalid packet type, transitioning to SOCKET_RECEIVING\n");
                socket->state = SOCKET_RECEIVING;
                break;
            }

            // Hadling reception of old packet: server didn't get last ACK - resend it with exact same sequence number.
            if(packet->sequence_number == socket->last_received_sequence_number) {
                if(!send_status_packet(socket, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_RECEIVING)) {
                    error("SOCKET_PROCESSING_RECEIVED_PACKET: send_status_packet of ACK which server didn't get error\n");
                    socket->response_status = SOCKET_STATUS_ERROR;
                }
                info("SOCKET_PROCESSING_RECEIVED_PACKET: resent ACK which server didn't get previously\n");
                break;
            }

            // Got the packet we wanted - send ack with received sequence number
            socket->last_received_sequence_number = packet->sequence_number;
            if(!send_status_packet(socket, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_IDLE)) {
                error("SOCKET_PROCESSING_RECEIVED_PACKET: send_status_packet of ACK error\n");
                socket->response_status = SOCKET_STATUS_ERROR;
            } else {
                socket->response_status = SOCKET_STATUS_OK;
            }
            socket->state = SOCKET_IDLE;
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


    if(!packet_create_data(&socket->send_packet, data, length, socket->sequence_number)) {
        socket->send_status = SOCKET_STATUS_ERROR;
        return SOCKET_TASK_REJECTED;
    }

    if(!packet_to_bytes(&socket->send_packet, socket->send_buffer, MAX_BUFFER_LENGTH, &socket->send_length)) {
        socket->send_status = SOCKET_STATUS_ERROR;
        return SOCKET_TASK_REJECTED;
    }

    socket->resend_counter = 0;
    socket->response_cached = false;
    socket->response_status = SOCKET_STATUS_UNAVAILABLE;
    socket->last_send_sequence_number = socket->sequence_number++;

    socket->state = SOCKET_SENDING;
    socket->send_status = SOCKET_STATUS_UNAVAILABLE;
    return SOCKET_TASK_STARTED;
}

SocketTaskStatus socket_receive(Socket *socket)
{
    if(!socket || !socket_is_connected(socket)) return SOCKET_TASK_REJECTED;

    if(socket->response_cached) {
        socket->response_cached = false;
        return SOCKET_TASK_STARTED;
    }

    if(socket->state != SOCKET_IDLE) {
        return SOCKET_TASK_BUSY;
    }

    socket->state = SOCKET_RECEIVING;
    socket->response_status = SOCKET_STATUS_UNAVAILABLE;
    return SOCKET_TASK_STARTED;
}

bool socket_get_response(Socket *socket, uint8_t **data, uint16_t *length, SocketStatus *status)
{
    if(!socket) return false;

    SocketStatus tmp_status;
    if(socket->state != SOCKET_IDLE || socket->response_status == SOCKET_STATUS_UNAVAILABLE) {
        tmp_status = SOCKET_STATUS_UNAVAILABLE;
    } else {
        tmp_status = socket->response_status;
    }

    if(status) {
        *status = tmp_status;
    }

    if(socket->response_status == SOCKET_STATUS_OK) {
        if(data) {
            *data = socket->received_packet.data;
        }

        if(length) {
            *length = socket->received_packet.length;
        }
    }

    return true;
}
