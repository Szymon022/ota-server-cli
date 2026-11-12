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

#define POLL_TIMEOUT_MS 50u
#define SERVER_REQUEST_BUFFER_MAX_SIZE 1024u

static Server server;
static Client client;

static void disconnect_client(Client *client)
{
    if(!client) return;
    if(client->fd >= 0) {
        shutdown(client->fd, SHUT_RDWR);
        close(client->fd);
        client->fd = -1;
    }
}

void handle_sigint(int sig)
{
    (void)sig;
    fprintf(stdout, "SIGINT: closing server fd\n");
    disconnect_client(&client);
    close(server.fd);
    exit(-1);
}

void print_help()
{
    fprintf(stderr, "Usage: prog -f <bin path> -v <version>\n");
}

static const SessionOps session_ops = {
    .write = connection_write,
    .on_data = connection_on_data,
    .on_send_done = connection_on_send_done 
};

static void handle_bytes(Framer *f, Session *s, const uint8_t *bytes, uint16_t length, uint32_t now_ms);
void parse_args(int argc, char **argv, char **fw_path, uint32_t *fw_version);

int main(int argc, char **argv) 
{
    char *fw_path;
    uint32_t fw_version;
    parse_args(argc, argv, &fw_path, &fw_version);

    App app;
    app_init(&app, fw_path, fw_version);

    struct sigaction sa;
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    srand(0);

    if(sigaction(SIGINT, &sa, NULL) == -1) {
        fprintf(stderr, "Failed to register SIGINT sigaction\n");
        exit(-1);
    }

    if(!server_init(&server, 8080)) {
        exit(-1);
    }

    printf("Server initialized\n");

    if(!server_listen(&server)) {
        perror("Failed to start listening for clients");
        exit(-1);
    }

    while(true) {
        Connection connection = { .app = &app };
        fprintf(stdout, "[INFO]: Awaiting client connection.\n");
        if(!server_accept(&server, &connection.client)) continue;
        fprintf(stdout, "[INFO]: Accepted client connection.\n");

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

#define EXPECTED_ARGS_NUM 5
#define PATH_ARG_POS 1
#define PATH_VALUE_POS 2
#define VERSION_ARG_POS 3
#define VERSION_VALUE_POS 4

void parse_args(int argc, char **argv, char **fw_path, uint32_t *fw_version)
{
    if(!fw_path || !fw_version) {
        fprintf(stderr, "parse_args: invalid arguments\n");
    }

    if(argc != EXPECTED_ARGS_NUM) {
        print_help();
        fprintf(stderr, "Invalid number of arguments\n");
        exit(-1);
    }

    if(strcmp("-f", argv[PATH_ARG_POS]) != 0) {
        print_help();
        fprintf(stderr, "Expected -f <bin path> as a first arg\n");
        exit(-1);
    }

    *fw_path = argv[PATH_VALUE_POS];

    FILE *f = fopen(*fw_path, "r");
    if(!f) {
        print_help();
        fprintf(stderr, "Cannot open %s file\n", *fw_path);
        exit(-1);
    }
    fclose(f);

    if(strcmp("-v", argv[VERSION_ARG_POS]) != 0) {
        print_help();
        fprintf(stderr, "Expected -v <version> as a second arg\n");
        exit(-1);
    }

    *fw_version = strtoul(argv[VERSION_VALUE_POS], NULL, 10);
    if(errno == EINVAL || errno == ERANGE) {
        print_help();
        fprintf(stderr, "Expected -v <version>, where <version> is uint32_t value\n");
    }

    fprintf(stdout, "Parsed args:\n");
    fprintf(stdout, "   -f=%s\n", *fw_path);
    fprintf(stdout, "   -v=%d\n", *fw_version);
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

