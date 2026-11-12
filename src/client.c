#include "client.h"
#include <stdint.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <stdbool.h>
#include "log.h"

#define LOG_TAG "CLIENT"

void client_init(Client *c)
{
    if(!c) return;
    c->fd = - 1;
}

IoResult client_write(Client *c, const uint8_t *data, uint16_t length)
{
    if(!c || c->fd < 0 || !data || length == 0) return IO_ERROR;

    uint16_t sent = 0;
    while(sent < length) {
        ssize_t send_bytes = send(c->fd, data + sent, length - sent, MSG_NOSIGNAL);
        if(send_bytes > 0) {
            sent += (uint16_t)send_bytes;
            continue;
        }
        if(send_bytes < 0) {
            if(errno == EINTR) {
                continue;
            } else if(errno == EPIPE || errno == ECONNRESET) {
                return IO_CLOSED;
            }
        }
        return IO_ERROR;
    }

    return IO_OK;
}

IoResult client_read(Client *c, uint8_t *data, uint16_t max_length, uint16_t *length)
{
    if(!c || c->fd < 0 || !data || max_length == 0) return IO_ERROR;

    if(length) *length = 0;

    while(true) {
        ssize_t received_bytes = recv(c->fd, data , max_length, 0);
        if(received_bytes > 0) {
            if(length) {
                *length = (uint16_t)received_bytes;
            }
            return IO_OK;
        }

        if(received_bytes == 0) {
            return IO_CLOSED;
        }     

        if(errno == EINTR) {
            continue;
        } else if(errno == EPIPE || errno == ECONNRESET) {
            return IO_CLOSED;
        }
        return IO_ERROR;
    }
}

void client_close(Client *c)
{
    if(!c || c->fd < 0) return;
    LOG_D("Closed connection\n");
    shutdown(c->fd, SHUT_RDWR);
    close(c->fd);
    c->fd = -1;
}
