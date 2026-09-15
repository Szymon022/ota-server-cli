#ifndef SERVER_DEFS_H
#define SERVER_DEFS_H

#include <stdint.h>

#define CONNECTION_QUEUE_MAX_SIZE 10

typedef struct {
    int fd;
} Client;

#define SERVER_MAX_BUFFER_SIZE 4096

typedef struct {
    int fd;
} Server;

typedef enum {
    IO_SUCCESS,
    IO_ERROR,
    IO_DISCONNECTED
} IOStatus;

#endif // SERVER_DEFS_H
