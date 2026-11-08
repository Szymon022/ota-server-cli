#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <errno.h>

#include "firmware.h"
#include "request.h"
#include "server.h"
#include "socket.h"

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

static char *fw_path;
static uint32_t fw_version;

void parse_args(int argc, char **argv, char **fw_path, uint32_t *fw_version);

int main(int argc, char **argv) 
{
    parse_args(argc, argv, &fw_path, &fw_version);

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
        printf("Server is listeing for connection\n");
        if(!server_accept(&server, &client)) {
            continue;
        }

        printf("Accepted connection fd=%d\n", client.fd);

        Socket socket;
        if(!socket_init(&socket, &server, &client)) {
            perror("Failed to create socket!");
            continue;
        }

        uint8_t *buffer;
        uint16_t buffer_length;
        SocketStatus status;

        while(true) {

            socket_receive(&socket);
            socket_tick_until_idle(&socket);
            socket_get_response(&socket, &buffer, &buffer_length, &status);

            if(status == SOCKET_STATUS_ERROR) {
                continue;
            } else if(status == SOCKET_STATUS_CONNECTION_LOST) {
                disconnect_client(&client);
                break;
            } else if (status == SOCKET_STATUS_UNAVAILABLE) {
                continue;
            }

            GetFwChunkRequest request;
            uint8_t response[2*1024];
            uint16_t response_length;
            if(parse_fw_version_info_request(buffer, buffer_length)) {
                uint32_t fw_version, fw_size, fw_crc32;
                if(fw_get_metadata(fw_path, &fw_version, &fw_size, &fw_crc32)) {
                    if(get_fw_version_info_response(response, &response_length, sizeof(response), fw_version, fw_size, fw_crc32)) {
                        printf("GET_FW_VERSION request: fw_version=%d, fw_size=%d bytes, fw_crc32=%08Xl\n", fw_version, fw_size, fw_crc32);
                    } else {
                        get_error_response(response, &response_length, sizeof(response), REQUEST_GET_FW_VERSION, RESPONSE_ERR);
                        fprintf(stderr, "Failed to create fw metadata response\n");
                    }
                } else {
                    get_error_response(response, &response_length, sizeof(response), REQUEST_GET_FW_VERSION, RESPONSE_ERR);
                    fprintf(stderr, "Failed to get fw metadata\n");
                }
            } else if(parse_fw_chunk_request(buffer, buffer_length, &request)) {
                if(get_fw_chunk_response(response, &response_length, sizeof(response), 
                            fw_path, request.fw_chunk_offset, request.fw_chunk_length)) {
                    printf("GET_FW_CHUNK: offset=%d, length=%d\n", request.fw_chunk_offset, request.fw_chunk_length);
                } else {
                    get_error_response(response, &response_length, sizeof(response), REQUEST_GET_FW_CHUNK, RESPONSE_ERR);
                    fprintf(stderr, "Failed to get fw chunk response\n");
                }
            } else {
                get_error_response(response, &response_length, sizeof(response), REQUEST_UNKNOWN, RESPONSE_ERR);
                fprintf(stderr, "Unknown request\n");
            }

            SocketTaskStatus send_status = socket_send(&socket, response, response_length);
            if(send_status != SOCKET_TASK_STARTED) {
                fprintf(stderr, "Failed to send bytes\n");
                disconnect_client(&client);
                break;
            }
            socket_tick_until_idle(&socket);

            if(socket.send_status == SOCKET_STATUS_OK) {
            } else if(socket.send_status == SOCKET_STATUS_CONNECTION_LOST) {
                disconnect_client(&client);
                break;
            }
        }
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
