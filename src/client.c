#include "client.h"
#include <openssl/err.h>
#include <openssl/ssl.h>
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
        size_t written = 0;
        ERR_clear_error();

        if(SSL_write_ex(c->ssl, data + sent, length - sent, &written)) {
            sent += (uint16_t)written;
            continue;
        }

        switch(SSL_get_error(c->ssl, 0)) {
            case SSL_ERROR_WANT_READ:
            case SSL_ERROR_WANT_WRITE:
                /* EINTR: retry with same args */
                continue;                       
            case SSL_ERROR_ZERO_RETURN:
                return IO_CLOSED;
            case SSL_ERROR_SYSCALL:
            {
                if(errno == EPIPE || errno == ECONNRESET) return IO_CLOSED;
                return IO_ERROR;
            }
            default:
                return IO_ERROR;
        }
    }

    return IO_OK;
}

IoResult client_read(Client *c, uint8_t *data, uint16_t max_length, uint16_t *length)
{
    if(!c || c->fd < 0 || !data || max_length == 0) return IO_ERROR;

    if(length) *length = 0;

    size_t nread = 0;
    ERR_clear_error();

    if(SSL_read_ex(c->ssl, data, max_length, &nread)) {
        if(length) {
            *length = (uint16_t)nread;
            return IO_OK;
        }
    }

    switch(SSL_get_error(c->ssl, 0)) {
        case SSL_ERROR_WANT_READ:
        case SSL_ERROR_WANT_WRITE:
        {
            /* nothing yet (timeout/EINTR), length = 0 */
            return IO_OK;                       
        }
        case SSL_ERROR_ZERO_RETURN:             
        {
            /* also covers EOF without close_notify */
            return IO_CLOSED;
        }
        case SSL_ERROR_SYSCALL:
        {
            if(errno == EPIPE || errno == ECONNRESET) return IO_CLOSED;
            return IO_ERROR;
        }
        default:
        {
            LOG_E("SSL_read_ex failed\n");
            ERR_print_errors_fp(stderr);
            return IO_ERROR;
        }
    }
}

void client_close(Client *c)
{
    if(!c || c->fd < 0) return;
    LOG_D("Closed connection\n");
    if(c->ssl) {
        SSL_shutdown(c->ssl);
        shutdown(c->fd, SHUT_RDWR);
        SSL_free(c->ssl);
        c->ssl = NULL;
    }
    c->fd = -1;
}
