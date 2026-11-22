#ifndef SERVER_DEFS_H
#define SERVER_DEFS_H

#include <openssl/types.h>
#include <stdbool.h>
#include <stdint.h>

#define CONNECTION_QUEUE_MAX_SIZE 10
#define SERVER_MAX_BUFFER_SIZE 4096

typedef struct {
    SSL_CTX *ctx;
    BIO *acceptor;
    bool is_listening;
} Server;

#endif // SERVER_DEFS_H
