#ifndef FRAMER_H
#define FRAMER_H

#include <stdint.h>
#include <stdbool.h>
#include "packet_defs.h"

#define FRAMER_BUFFER_MAX_SIZE (1024*2)

typedef enum {
    FRAMER_NONE,
    FRAMER_PACKET,
    FRAMER_BAD_CRC
} FramerResult;

typedef struct {
    uint8_t buffer[FRAMER_BUFFER_MAX_SIZE];
    uint16_t length;
} Framer;

bool framer_init(Framer *framer);
uint16_t framer_space_left(const Framer *framer);
bool framer_feed(Framer *framer, const uint8_t *bytes, uint16_t length);

/* 
 * FRAMER_NONE      : no complete frame yet (garbage already skipped)
 * FRAMER_PACKET    : complete, CRC-valid packet
 * FRAMER_BAD_CRC   : a complete-looking frame failed its CRC
 */
FramerResult framer_peek(Framer *framer, Packet *packet);
void framer_consume(Framer *framer, const Packet *packet);

#endif //FRAMER_H
