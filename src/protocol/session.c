#include "session.h"
#include "packet.h"
#include "packet_defs.h"
#include <stdint.h>
#include <stdio.h>

static void finish_send(Session *s, SessionSendResult send_result);
static void send_status(Session *s, PacketType type, uint8_t sequence_number);
static void resend(Session *s, uint32_t now_ms);

void session_init(Session *s, const SessionOps *ops, void *context)
{
    if(!s || !ops) return;
    s->context = context;
    s->ops = ops;
    session_reset(s);
}

void session_reset(Session *s)
{
    if(!s) return;

    s->tx_length = 0;
    s->tx_pending = false;
    s->tx_write_failed = false;
    s->tx_sequence = 0;

    s->retries = 0;
    s->deadline_ms = 0;

    s->last_rx_seqence = -1;
    fprintf(stdout, "[SESSION]: Reset session\n");
}

void session_on_packet(Session *s, const Packet *packet, uint32_t now_ms)
{
    if(!s || !packet) return;

    switch(packet->type) {
        case ACK:
        {
            fprintf(stdout, "[SESSION]: Received ACK\n");
            if(s->tx_pending && packet->sequence_number == s->tx_sequence) {
                finish_send(s, SESSION_SEND_OK);
            }
            break;
        }

        case RESEND:
        {
            fprintf(stdout, "[SESSION]: Received RESEND\n");
            if(s->tx_pending) {
                resend(s, now_ms);
            }
            break;
        }

        case DATA:
        {
            fprintf(stdout, "[SESSION]: Received DATA\n");
            send_status(s, ACK, packet->sequence_number);
            
            // handle duplicate DATA packet arrival
            if(packet->sequence_number == s->last_rx_seqence) {
                fprintf(stdout, "[SESSION]: Duplicate DATA\n");
                // DATA was duplicate so the response was also lost. Resend it.
                if(s->tx_pending) resend(s, now_ms);
                break;
            }

            s->last_rx_seqence = packet->sequence_number;

            // implicit ACK - client send DATA withouth acking previous packet
            if(s->tx_pending) {
                fprintf(stdout, "[SESSION]: Client send DATA without acking previous packet\n");
                finish_send(s, SESSION_SEND_OK);
            }

            if(s->ops->on_data) {
                s->ops->on_data(s->context, packet->data, packet->length);
            }

            break;
        }
    }
}

void session_on_bad_frame(Session *s)
{
    fprintf(stdout, "[SESSION]: Handling bad frame\n");
    send_status(s, RESEND, 0);
}

SessionTaskStatus session_send(Session *s, const uint8_t *payload, uint16_t length, uint32_t now_ms)
{
    if(!s || !payload || length == 0) return SESSION_TASK_REJECTED;
    if(s->tx_pending) return SESSION_TASK_BUSY;

    Packet packet;
    if(!packet_create_data(&packet, (uint8_t *)payload, length, s->tx_sequence + 1)) {
        return SESSION_TASK_REJECTED;
    }
    if(!packet_to_bytes(&packet, s->tx_buffer, sizeof(s->tx_buffer), &s->tx_length)) {
        return SESSION_TASK_REJECTED;
    }

    s->tx_sequence += 1;
    s->tx_pending = true;
    s->retries = 0;

    if(s->ops->write) {
        s->tx_write_failed = !s->ops->write(s->context, s->tx_buffer, s->tx_length);
    } else {
        s->tx_write_failed = true;
    }
    s->deadline_ms = now_ms + SESSION_ACK_TIMEOUT_MS;

    return SESSION_TASK_STARTED;
}

void session_tick(Session *s, uint32_t now_ms)
{
    if(!s || !s->tx_pending) return;

    // protecting against wraparound in now_ms >= s->deadline_ms expression
    bool expired = (int32_t)(now_ms - s->deadline_ms) >= 0;
    if(expired) {
        fprintf(stdout, "[SESSION]: Expired ACK wait. Resending DATA packet\n");
        resend(s, now_ms);
    } else if(s->tx_write_failed && s->ops->write) {
        fprintf(stdout, "[SESSION]: Write failed. Retrying\n");
        bool is_success = s->ops->write(s->context, s->tx_buffer, s->tx_length); 
        s->tx_write_failed = !is_success;
    }
}

static void finish_send(Session *s, SessionSendResult send_result)
{
    if(!s) return;

    s->tx_pending = false;
    s->tx_length = 0;
    if(s->ops->on_send_done) {
        fprintf(stdout, "[SESSION]: Finished send. Result=%s\n", send_result == SESSION_SEND_OK ? "SESSION_SEND_OK" : "SESSION_SEND_TIMEOUT");
        s->ops->on_send_done(s->context, send_result);
    }
}

static void send_status(Session *s, PacketType type, uint8_t sequence_number)
{
    if(!s) return;
    
    Packet packet;
    uint8_t buffer[PACKET_HEADER_BYTES + PACKET_CRC_BYTES];
    if(!packet_create_status(&packet, type, sequence_number)) return;

    uint16_t length;
    if(!packet_to_bytes(&packet, buffer, sizeof(buffer), &length)) return;

    if(s->ops->write) {
        fprintf(stdout, "[SESSION]: Sending status %s\n", type == ACK ?  "ACK" 
                    : type == RESEND ? "RESEND" 
                    : type == DATA ? "DATA" : "UNKNOWN");
        s->ops->write(s->context, buffer, length);
    }
}

static void resend(Session *s, uint32_t now_ms)
{
    if(!s) return;

    if(s->retries >= SESSION_MAX_RETRIES) {
        fprintf(stdout, "[SESSION]: Exceeded SESSION_MAX_RETRIES.\n");
        finish_send(s, SESSION_SEND_TIMEOUT);
        return;
    }

    s->retries += 1;

    if(s->ops->write) {
        bool is_success = s->ops->write(s->context, s->tx_buffer, s->tx_length);
        s->tx_write_failed = !is_success;
    }
    s->deadline_ms = now_ms + SESSION_ACK_TIMEOUT_MS;
}
