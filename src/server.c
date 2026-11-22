#include "server.h"
#include "server_defs.h"
#include <openssl/bio.h>
#include <openssl/prov_ssl.h>
#include <openssl/types.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdlib.h>
#include <stdbool.h>
#include <unistd.h>
#include <error.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include "log.h"

#define LOG_TAG "SERVER"
#define TLS_HANDSHAKE_TIMEOUT_MS 5000u
#define CLIENT_READ_TIMEOUT_MS 200u

static bool set_socket_timeout(int fd, int opt, int ms)
{
    struct timeval tv = { .tv_sec = ms / 1000, .tv_usec = (ms % 1000) * 1000 };
    return setsockopt(fd, SOL_SOCKET, opt, &tv, sizeof(tv)) == 0;
}

static SSL_CTX *tls_ctx_create(const char *cert_path, const char *key_path)
{
    if(!cert_path || !key_path) return NULL;

    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    if(!ctx) {
        ERR_print_errors_fp(stderr);
        LOG_E("Failed to create SSL_CTX\n");
        return NULL;
    }

    if(!SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION)) {
        ERR_print_errors_fp(stderr);
        LOG_E("Failed to set min protocol version\n");
        SSL_CTX_free(ctx);
        return NULL;
    }

    uint64_t opts = SSL_OP_IGNORE_UNEXPECTED_EOF
                       | SSL_OP_NO_RENEGOTIATION
                       | SSL_OP_CIPHER_SERVER_PREFERENCE;

    SSL_CTX_set_options(ctx, opts);

    if(SSL_CTX_use_certificate_chain_file(ctx, cert_path) <= 0) {
        ERR_print_errors_fp(stderr);
        LOG_E("Failed to load server .pem file\n");
        SSL_CTX_free(ctx);
        return NULL;
    }

    if(SSL_CTX_use_PrivateKey_file(ctx, key_path, SSL_FILETYPE_PEM) <= 0) {
        ERR_print_errors_fp(stderr);
        LOG_E("Failed to load server private key file\n");
        SSL_CTX_free(ctx);
        return NULL;
    }

    SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, NULL);

    return ctx;
}

bool server_init(Server *server, const char *port, const char *cert_path, const char *key_path)
{
    if(!server || port <= 0) return false;

    server->ctx = NULL;
    server->acceptor = NULL;

    SSL_CTX *ctx = tls_ctx_create(cert_path, key_path);
    if(!ctx) {
        LOG_E("Failed to init tls ctx\n");
        return false;
    }

    BIO *acceptor = BIO_new_accept(port);
    if(!acceptor) {
        SSL_CTX_free(ctx);
        ERR_print_errors_fp(stderr);
        LOG_E("Failed to create BIO acceptor\n");
        return false;
    }

    BIO_set_bind_mode(acceptor, BIO_BIND_REUSEADDR);

    server->ctx = ctx;
    server->acceptor = acceptor;

    return true;
}

bool server_listen(Server *server)
{
    if(!server) return false;
    if(server->is_listening) return true;

    if(BIO_do_accept(server->acceptor) <= 0) {
        LOG_E("Failed to start server listen\n");
        ERR_print_errors_fp(stderr);
        return false;
    }

    server->is_listening = true;

    return true;
}

bool server_accept(const Server *server, Client *client)
{
    if(!server || !client) return false;

    ERR_clear_error();

    if(BIO_do_accept(server->acceptor) <= 0) {
        LOG_E("Failed to accept new connection\n");
        return false;
    }

    BIO *client_bio = BIO_pop(server->acceptor);
    LOG_D("Accepted new client connection\n");

    int client_fd = (int)BIO_get_fd(client_bio, NULL);

    int flag = 1;
    if(setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &flag, sizeof(flag)) != 0) {
        LOG_E("Failed to set TCP_NODELAY\n");
        BIO_free(client_bio);
        return false;
    }

    SSL *ssl = SSL_new(server->ctx);
    if(!ssl) {
        LOG_E("Failed to create ssl ctx for client\n");
        ERR_print_errors_fp(stderr);
        BIO_free(client_bio);
        return false;
    }

    SSL_set_bio(ssl, client_bio, client_bio);

    set_socket_timeout(client_fd, SO_RCVTIMEO, TLS_HANDSHAKE_TIMEOUT_MS);
    set_socket_timeout(client_fd, SO_SNDTIMEO, TLS_HANDSHAKE_TIMEOUT_MS);

    if(SSL_accept(ssl) <= 0) {
        ERR_print_errors_fp(stderr);
        LOG_E("Failed to perform ssl handshake with client\n");
        SSL_free(ssl);
        return false;
    }

    set_socket_timeout(client_fd, SO_SNDTIMEO, 0);
    set_socket_timeout(client_fd, SO_RCVTIMEO, CLIENT_READ_TIMEOUT_MS);

    client->fd = client_fd;
    client->ssl = ssl;
    return true;
}
