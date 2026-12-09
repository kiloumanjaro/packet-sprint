#include "client/udp.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "common/datagram.h"
#include "common/net.h"
#include "common/protocol.h"

static int offer_port(const char *text)
{
    const char *args = proto_args(text, "OFFER");
    int port, players, max;

    if (!args || proto_uint(&args) != PROTO_VERSION || *args++ != ' ')
        return -1;
    port = proto_uint(&args);
    if (port < 1 || port > 65535 || *args++ != ' ')
        return -1;
    players = proto_uint(&args);
    if (players < 0 || *args++ != ' ')
        return -1;
    max = proto_uint(&args);
    if (max < MIN_PLAYERS || max > MAX_PLAYERS || players > max || *args++ != ' ')
        return -1;
    if (strcmp(args, "LOBBY") && strcmp(args, "COUNTDOWN") &&
        strcmp(args, "RACE") && strcmp(args, "RESULTS"))
        return -1;
    return port;
}

int udp_discover(int port, struct sockaddr_in *peer)
{
    struct sockaddr_in dest = {
        .sin_family = AF_INET,
        .sin_port = htons((unsigned short)port),
        .sin_addr.s_addr = htonl(INADDR_BROADCAST)
    };
    struct pollfd pfd = {.fd = socket(AF_INET, SOCK_DGRAM, 0), .events = POLLIN};
    char text[MAX_LINE + 1];
    int on = 1, found = -1, len;
    long long deadline;

    if (pfd.fd < 0)
        return -1;
    if (set_nonblocking(pfd.fd) == 0) {
        len = snprintf(text, sizeof text, "DISCOVER %d", PROTO_VERSION);
        if (setsockopt(pfd.fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof on) == 0)
            sendto(pfd.fd, text, len, 0, (const struct sockaddr *)&dest, sizeof dest);
        dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        sendto(pfd.fd, text, len, 0, (const struct sockaddr *)&dest, sizeof dest);

        deadline = now_ms() + DISCOVERY_MS;
        for (long long wait; (wait = deadline - now_ms()) > 0; ) {
            int ready = poll(&pfd, 1, (int)wait);

            if (ready < 0 && errno == EINTR)
                continue;
            if (ready <= 0)
                break;
            if (datagram_read(pfd.fd, text, peer) != 1)
                continue;
            port = offer_port(text);
            if (port > 0) {
                peer->sin_port = htons((unsigned short)port);
                found = 0;
                break;
            }
        }
    }
    close(pfd.fd);
    return found;
}

/* The server's address as the TCP connection sees it. Its STANDINGS may come from another
   of its addresses (a laptop on Wi-Fi and Ethernet), so the socket is not connected:
   datagrams are accepted from any address, but only from the server's port. */
static struct sockaddr_in server;

int udp_open(int tcp)
{
    socklen_t len = sizeof server;
    int fd;

    if (getpeername(tcp, (struct sockaddr *)&server, &len) < 0 ||
        server.sin_family != AF_INET)
        return -1;
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return -1;
    if (set_nonblocking(fd) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int udp_read(int fd, char text[MAX_LINE + 1])
{
    struct sockaddr_in from;
    int got = datagram_read(fd, text, &from);

    return got == 1 && from.sin_port != server.sin_port ? 0 : got;
}

void udp_hello(int fd, int id, unsigned long long token)
{
    char text[MAX_LINE];
    int n = snprintf(text, sizeof text, "HELLO %d %016llx", id, token);

    sendto(fd, text, (size_t)n, 0, (const struct sockaddr *)&server, sizeof server);
}
