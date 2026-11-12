#ifndef SESSION_H
#define SESSION_H

#include <stdint.h>
#include <stdbool.h>

#include "packet_defs.h"

#define MAX_BUFFER_LENGTH (2*1024U)

#define SESSION_ACK_TIMEOUT_MS 5000u
#define SESSION_MAX_RETRIES 5

typedef enum {
    SESSION_SEND_OK,
    SESSION_SEND_TIMEOUT
} SessionSendResult;

typedef enum {
    SESSION_TASK_STARTED,
    SESSION_TASK_BUSY,
    SESSION_TASK_REJECTED
} SessionTaskStatus;

typedef struct {
    bool (*write)(void *context, const uint8_t *buf, uint16_t len);
    void (*on_data)(void *context, const uint8_t *payload, uint16_t len);
    void (*on_send_done)(void *context, SessionSendResult result);
} SessionOps;

typedef struct {
    const SessionOps *ops;
    void *context;

    uint8_t tx_buffer[MAX_BUFFER_LENGTH];
    uint16_t tx_length;
    bool tx_pending;
    bool tx_write_failed;
    uint8_t tx_sequence;
    // uint8_t next_sequence; 
    uint8_t retries;
    uint32_t deadline_ms;

    int16_t  last_rx_seqence;
} Session;

void session_init(Session *s, const SessionOps *ops, void *context);
void session_reset(Session *s);

void session_on_packet(Session *s, const Packet *packet, uint32_t now_ms);
void session_on_bad_frame(Session *s);

SessionTaskStatus session_send(Session *s, const uint8_t *payload, uint16_t length, uint32_t now_ms);
void  session_tick(Session *s, uint32_t now_ms);

#endif // SESSION_H
