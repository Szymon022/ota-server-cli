#include "framer.h"
#include "packet.h"
#include <string.h>

static void framer_drop(Framer *framer, uint16_t n);

bool framer_init(Framer *framer)
{
    if(!framer) return false;

    framer->length = 0;
    framer->buffer[framer->length] = '\0';

    return true;
}

uint16_t framer_space_left(const Framer *framer)
{
    if(!framer) return 0;
    return FRAMER_BUFFER_MAX_SIZE - framer->length - 1;
}

bool framer_feed(Framer *framer, const uint8_t *bytes, uint16_t length)
{
    if(!framer || !bytes) return false;
    if(length > framer_space_left(framer)) return false;

    memcpy(framer->buffer + framer->length, bytes, length);
    framer->length += length;
    framer->buffer[framer->length] = '\0';

    return true;
}

FramerResult framer_peek(Framer *framer, Packet *packet)
{
    if(!framer || !packet) return FRAMER_NONE;

    while(framer->length > 0) {
        uint16_t skip = 0;
        while(skip < framer->length && framer->buffer[skip] != (PACKET_SYNC_BYTES & 0xFF)) {
            skip++;
        }
        if(skip > 0) framer_drop(framer, skip);
        if(framer->length == 0) return FRAMER_NONE;

        switch(packet_parse(framer->buffer, framer->length, packet)) {
            case PACKET_PARSE_INCOMPLETE: 
            {
                return FRAMER_NONE;
            }

            case PACKET_PARSE_INVALID:
            {
                framer_drop(framer, 1);
                continue;
            }

            case PACKET_PARSE_OK:
            {
                if(packet_verify_crc(packet)) return FRAMER_PACKET;
                framer_drop(framer, 1);
                return FRAMER_BAD_CRC;
            }
        }
    }

    return FRAMER_NONE;
}

void framer_consume(Framer *framer, const Packet *packet)
{
    framer_drop(framer, packet_get_size(packet));
}

static void framer_drop(Framer *framer, uint16_t n)
{
    if(n > framer->length) {
        n = framer->length;
    }

    memmove(framer->buffer, framer->buffer + n, framer->length - n);
    framer->length -= n;
    framer->buffer[framer->length] = '\0';
}
