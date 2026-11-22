#ifndef CLIENT_H
#define CLIENT_H

#include <openssl/types.h>
#include <stdint.h>

typedef enum {
    IO_OK,
    IO_CLOSED,
    IO_ERROR
} IoResult;

typedef struct {
    int fd;
    SSL *ssl;
} Client;

void client_init(Client *c);
IoResult client_write(Client *c, const uint8_t *data, uint16_t length);
IoResult client_read(Client *c, uint8_t *data, uint16_t max_length, uint16_t *length);
void client_close(Client *c);

#endif // CLIENT_H
