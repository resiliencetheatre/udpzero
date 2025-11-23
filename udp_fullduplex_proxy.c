/*
 * udp_fullduplex_proxy - proxy software for UDP packets
 * 
 * Copyright (C) 2025 Resilience Theatre
 * 
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 * 
 * Full-duplex UDP proxy:
 * 
 * - Sends a HELLO to SERVER_IP:SERVER_PORT to punch CGNAT
 *   and learn local SOURCE_IP:SOURCE_PORT.
 * - Uses that same socket to:
 *     * receive packets from server and forward to 127.0.0.1:LOCAL_OUT_PORT
 * - Simultaneously:
 *     * listens on 127.0.0.1:LOCAL_IN_PORT and forwards packets to server.
 * 
 * Usage:
 *   ./udp_fullduplex_proxy <LOCAL_IN_PORT> <SERVER_IP> <SERVER_PORT> [LOCAL_OUT_PORT]
 * 
 * Example:
 *   ./udp_fullduplex_proxy 7000 [server_ip] 40000
 *   (forwards localhost:7000 -> server:40000, and server -> localhost:6000)
 * 
 *   ./udp_fullduplex_proxy 7000 203.0.113.1 40000 6001
 *   (same, but forwards server -> localhost:6001)
 * 
 * 
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/select.h>

#define HELLO_MSG "HELLO"
#define BUFFER_SIZE 65535

static void die(const char *msg) {
    perror(msg);
    exit(EXIT_FAILURE);
}

int main(int argc, char *argv[])
{
    if (argc < 4 || argc > 5) {
        fprintf(stderr,
            "Usage: %s <LOCAL_IN_PORT> <SERVER_IP> <SERVER_PORT> [LOCAL_OUT_PORT]\n"
            "Example: %s 7000 203.0.113.1 40000  # server->localhost:6000\n"
            "         %s 7000 203.0.113.1 40000 6001\n",
            argv[0], argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    int local_in_port = atoi(argv[1]);
    const char *server_ip = argv[2];
    int server_port = atoi(argv[3]);
    int local_out_port = (argc == 5) ? atoi(argv[4]) : 6000;

    if (local_in_port <= 0 || local_in_port > 65535) {
        fprintf(stderr, "Invalid LOCAL_IN_PORT: %s\n", argv[1]);
        return EXIT_FAILURE;
    }
    if (server_port <= 0 || server_port > 65535) {
        fprintf(stderr, "Invalid SERVER_PORT: %s\n", argv[3]);
        return EXIT_FAILURE;
    }
    if (local_out_port <= 0 || local_out_port > 65535) {
        fprintf(stderr, "Invalid LOCAL_OUT_PORT: %d\n", local_out_port);
        return EXIT_FAILURE;
    }

    printf("Full-duplex UDP proxy\n");
    printf("  Local in  : 127.0.0.1:%d  (to server)\n", local_in_port);
    printf("  Server    : %s:%d\n", server_ip, server_port);
    printf("  Local out : 127.0.0.1:%d  (from server)\n", local_out_port);

    // 1) Socket for receiving local outbound traffic (localhost -> server)
    int sock_local_in = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_local_in < 0)
        die("socket(sock_local_in)");

    struct sockaddr_in local_in_addr;
    memset(&local_in_addr, 0, sizeof(local_in_addr));
    local_in_addr.sin_family = AF_INET;
    local_in_addr.sin_port = htons(local_in_port);
    local_in_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1

    if (bind(sock_local_in, (struct sockaddr *)&local_in_addr, sizeof(local_in_addr)) < 0)
        die("bind(sock_local_in)");

    printf("Listening for outgoing app traffic on 127.0.0.1:%d\n", local_in_port);

    // 2) Socket for server (this one punches the NAT and is used both ways)
    int sock_server = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_server < 0)
        die("socket(sock_server)");

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server_port);
    if (inet_pton(AF_INET, server_ip, &server_addr.sin_addr) != 1)
        die("inet_pton(server_addr)");

    // Optional: connect() so we can use send/recv instead of sendto/recvfrom.
    if (connect(sock_server, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
        die("connect(sock_server)");

    // 3) Send HELLO to punch CGNAT
    ssize_t sent = send(sock_server, HELLO_MSG, strlen(HELLO_MSG), 0);
    if (sent < 0)
        die("send(HELLO)");

    printf("Sent HELLO to %s:%d\n", server_ip, server_port);

    // 4) Discover local SOURCE_IP:SOURCE_PORT used by sock_server
    struct sockaddr_in local_src_addr;
    socklen_t local_src_len = sizeof(local_src_addr);
    if (getsockname(sock_server, (struct sockaddr *)&local_src_addr, &local_src_len) < 0)
        die("getsockname(sock_server)");

    char local_src_ip[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &local_src_addr.sin_addr, local_src_ip, sizeof(local_src_ip)))
        die("inet_ntop(local_src)");

    int local_src_port = ntohs(local_src_addr.sin_port);
    printf("Using SOURCE_IP:SOURCE_PORT = %s:%d towards server\n",
           local_src_ip, local_src_port);

    // 5) Socket for forwarding server -> local_out (127.0.0.1:local_out_port)
    int sock_local_out = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_local_out < 0)
        die("socket(sock_local_out)");

    struct sockaddr_in local_out_addr;
    memset(&local_out_addr, 0, sizeof(local_out_addr));
    local_out_addr.sin_family = AF_INET;
    local_out_addr.sin_port = htons(local_out_port);
    local_out_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1

    printf("Will forward server traffic to 127.0.0.1:%d\n", local_out_port);

    // 6) Main loop: multiplex between sock_local_in and sock_server
    printf("Entering full-duplex loop...\n");

    for (;;) {
        fd_set readfds;
        FD_ZERO(&readfds);

        FD_SET(sock_local_in, &readfds);
        FD_SET(sock_server, &readfds);

        int maxfd = (sock_local_in > sock_server) ? sock_local_in : sock_server;

        int ret = select(maxfd + 1, &readfds, NULL, NULL, NULL);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            die("select");
        }

        // Data from local app -> forward to server
        if (FD_ISSET(sock_local_in, &readfds)) {
            char buf[BUFFER_SIZE];
            struct sockaddr_in from_addr;
            socklen_t from_len = sizeof(from_addr);

            ssize_t n = recvfrom(sock_local_in, buf, sizeof(buf), 0,
                                 (struct sockaddr *)&from_addr, &from_len);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                perror("recvfrom(sock_local_in)");
            } else if (n > 0) {
                char from_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &from_addr.sin_addr, from_ip, sizeof(from_ip));
                int from_port = ntohs(from_addr.sin_port);

                printf("[LOCAL->SERVER] %zd bytes from %s:%d -> %s:%d\n",
                       n, from_ip, from_port, server_ip, server_port);

                ssize_t s = send(sock_server, buf, n, 0);
                if (s < 0) {
                    perror("send(sock_server)");
                }
            }
        }

        // Data from server -> forward to local app (127.0.0.1:local_out_port)
        if (FD_ISSET(sock_server, &readfds)) {
            char buf[BUFFER_SIZE];

            // Because we used connect(), recv() only gives data from server
            ssize_t n = recv(sock_server, buf, sizeof(buf), 0);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                perror("recv(sock_server)");
            } else if (n == 0) {
                // UDP doesn't really do "connection closed", but just in case
                printf("recv(sock_server) returned 0; server may be unreachable.\n");
            } else {
                printf("[SERVER->LOCAL] %zd bytes from %s:%d -> 127.0.0.1:%d\n",
                       n, server_ip, server_port, local_out_port);

                ssize_t s = sendto(sock_local_out, buf, n, 0,
                                   (struct sockaddr *)&local_out_addr,
                                   sizeof(local_out_addr));
                if (s < 0) {
                    perror("sendto(sock_local_out)");
                }
            }
        }
    }

    // Not reached
    close(sock_local_in);
    close(sock_server);
    close(sock_local_out);
    return EXIT_SUCCESS;
}
