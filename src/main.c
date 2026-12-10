#include <openssl/bio.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <poll.h>
#include <errno.h>

#include "app.h"
#include "framer.h"
#include "utils.h"
#include "server.h"
#include "client.h"
#include "server_defs.h"
#include "session.h"
#include "connection.h"
#include "log.h"

#define LOG_TAG "MAIN"

#define POLL_TIMEOUT_MS 50u
#define SERVER_REQUEST_BUFFER_MAX_SIZE 1024u

static Server server;
static Client client;

void handle_sigint(int sig)
{
    (void)sig;
    LOG_E("SIGINT closing server fd\n");
    client_close(&client);
    BIO_free_all(server.acceptor);
    exit(-1);
}

void print_help()
{
    LOG_E("Usage: prog -p <port> -f <bin_path> -v <version> -c <cert_path> -k <key_path>\n");
}

static const SessionOps session_ops = {
    .write = connection_write,
    .on_data = connection_on_data,
    .on_send_done = connection_on_send_done 
};

static void handle_bytes(Framer *f, Session *s, const uint8_t *bytes, uint16_t length, uint32_t now_ms);
void parse_args(int argc, char **argv, char **fw0_path, char **fw1_path, uint32_t *fw_version, char **cert_path, char **key_path, char **port);

int main(int argc, char **argv) 
{
    char *fw0_path;
    char *fw1_path;
    char *cert_path;
    char *key_path;
    char *port;
    uint32_t fw_version;
    parse_args(argc, argv, &fw0_path, &fw1_path, &fw_version, &cert_path, &key_path, &port);

    App app;
    app_init(&app, fw0_path, fw1_path, fw_version);

    struct sigaction sa;
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    srand(0);

    if(sigaction(SIGINT, &sa, NULL) == -1) {
        LOG_E("Failed to register SIGINT sigaction\n");
        exit(-1);
    }

    if(!server_init(&server, port, cert_path, key_path)) {
        exit(-1);
    }

    LOG_D("Server initialized\n");

    if(!server_listen(&server)) {
        LOG_E("Failed to start listening for clients\n");
        exit(-1);
    }

    while(true) {
        Connection connection = { 
            .app = &app,
            .client.fd = -1
        };
        LOG_D("Awaiting client connection.\n");
        if(!server_accept(&server, &connection.client)) continue;
        LOG_D("Accepted client connection.\n");

        framer_init(&connection.framer);
        session_init(&connection.session, &session_ops, &connection);

        while(!connection.is_dead) {
            struct pollfd pfd = { connection.client.fd, POLLIN, 0 };
            poll(&pfd, 1, POLL_TIMEOUT_MS);

            if(pfd.revents & (POLLIN | POLLHUP | POLLERR)) {
                uint8_t buffer[SERVER_REQUEST_BUFFER_MAX_SIZE];
                uint16_t length;
                if(client_read(&connection.client, buffer, sizeof(buffer), &length) != IO_OK) {
                    break;
                }
                handle_bytes(&connection.framer, &connection.session, buffer, length, now_ms());
            }
            session_tick(&connection.session, now_ms());
        }
        client_close(&connection.client);
    }
    return 0;
}

#define EXPECTED_ARGS_NUM 13

#define PORT_ARG_POS 1
#define PORT_VALUE_POS 2

#define FW_PATH0_ARG_POS 3
#define FW_PATH0_VALUE_POS 4
#define FW_PATH1_ARG_POS 5
#define FW_PATH1_VALUE_POS 6
#define FW_VERSION_ARG_POS 7
#define FW_VERSION_VALUE_POS 8

#define CERT_PATH_ARG_POS 9
#define CERT_PATH_VALUE_POS 10
#define KEY_PATH_ARG_POS 11
#define KEY_PATH_VALUE_POS 12

void parse_args(int argc, char **argv, char **fw0_path, char **fw1_path, uint32_t *fw_version, char **cert_path, char **key_path, char **port)
{
    if(!fw0_path || !fw1_path || !fw_version || !cert_path || !key_path || !port) {
        LOG_E("parse_args: invalid arguments\n");
        exit(-1);
    }

    if(argc != EXPECTED_ARGS_NUM) {
        print_help();
        LOG_E("Invalid number of arguments\n");
        exit(-1);
    }

    if(strcmp("-f0", argv[FW_PATH0_ARG_POS]) != 0) {
        print_help();
        LOG_E("Expected -f0 <bin path> as a first arg\n");
        exit(-1);
    }

    *fw0_path = argv[FW_PATH0_VALUE_POS];

    FILE *f = fopen(*fw0_path, "r");
    if(!f) {
        print_help();
        LOG_E("Cannot open %s file\n", *fw0_path);
        exit(-1);
    }
    fclose(f);

    if(strcmp("-f1", argv[FW_PATH1_ARG_POS]) != 0) {
        print_help();
        LOG_E("Expected -f1 <bin path>\n");
        exit(-1);
    }

    *fw1_path = argv[FW_PATH1_VALUE_POS];

    f = fopen(*fw1_path, "r");
    if(!f) {
        print_help();
        LOG_E("Cannot open %s file\n", *fw1_path);
        exit(-1);
    }
    fclose(f);

    if(strcmp("-v", argv[FW_VERSION_ARG_POS]) != 0) {
        print_help();
        LOG_E("Expected -v <version>\n");
        exit(-1);
    }

    *fw_version = strtoul(argv[FW_VERSION_VALUE_POS], NULL, 10);
    if(errno == EINVAL || errno == ERANGE) {
        print_help();
        LOG_E("Expected -v <version>, where <version> is uint32_t value\n");
    }

    if(strcmp("-p", argv[PORT_ARG_POS]) != 0) {
        print_help();
        LOG_E("Expected -p <port>\n");
        exit(-1);
    }
    *port = argv[PORT_VALUE_POS];

    if(strcmp("-k", argv[KEY_PATH_ARG_POS]) != 0) {
        print_help();
        LOG_E("Expected -k arg\n");
        exit(-1);
    }
    *key_path = argv[KEY_PATH_VALUE_POS];

    f = fopen(*key_path, "r");
    if(!f) {
        print_help();
        LOG_E("Cannot open %s file\n", *key_path);
        exit(-1);
    }
    fclose(f);

    if(strcmp("-c", argv[CERT_PATH_ARG_POS]) != 0) {
        print_help();
        LOG_E("Expected -c arg\n");
        exit(-1);
    }
    *cert_path = argv[CERT_PATH_VALUE_POS];

    f = fopen(*cert_path, "r");
    if(!f) {
        print_help();
        LOG_E("Cannot open %s file\n", *cert_path);
        exit(-1);
    }
    fclose(f);

    LOG_D("Parsed args:\n");
    LOG_D("   -p=%s\n", *port);
    LOG_D("   -k=%s\n", *key_path);
    LOG_D("   -c=%s\n", *cert_path);
    LOG_D("   -f0=%s\n", *fw0_path);
    LOG_D("   -f1=%s\n", *fw1_path);
    LOG_D("   -v=%d\n", *fw_version);
}

static void handle_bytes(Framer *f, Session *s, const uint8_t *bytes, uint16_t length, uint32_t now_ms)
{
    if(!f || !s || !bytes) return;

    while(length > 0) {
        uint16_t n = framer_space_left(f);
        if(n > length) n = length;
        framer_feed(f, bytes, n);
        bytes += n;
        length -= n;

        Packet packet;
        while(true) {
            FramerResult result = framer_peek(f, &packet);
            if(result == FRAMER_PACKET) {
                session_on_packet(s, &packet, now_ms);
                framer_consume(f, &packet);
            } else if(result == FRAMER_BAD_CRC) {
                session_on_bad_frame(s);
            } else {
                break;
            }
        }
    }
}

