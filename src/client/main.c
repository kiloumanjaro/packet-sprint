/* Client. Working now (M0): connects, joins, prints what the server says, and sends
   each line you type as a raw protocol message (try PING).

   The client uses select() although the server uses poll(): the macOS manual says
   poll() does not support devices, and the keyboard is a device. */

#include <errno.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "common/config.h"
#include "common/net.h"
#include "common/protocol.h"

static int connect_to(const char *host, const char *port)
{
    struct addrinfo hints, *list, *a;
    int fd = -1;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &list) != 0)
        return -1;
    for (a = list; a != NULL; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0)
            continue;
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0)
            break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(list);
    return fd;
}

static int send_all(int fd, const char *data, size_t len)
{
    while (len > 0) {
        ssize_t n = send(fd, data, len, 0);

        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            return -1;
        data += n;
        len -= (size_t)n;
    }
    return 0;
}

/* Never print server bytes raw: they could contain terminal escape codes. */
static void print_safe(const char *s)
{
    for (; *s != '\0'; s++)
        putchar(*s >= ' ' && *s <= '~' ? *s : '?');
    putchar('\n');
    fflush(stdout);
}

int main(int argc, char **argv)
{
    static LineBuf from_server, from_keyboard;
    char line[MAX_LINE], msg[MAX_LINE + 1], default_port[8];
    const char *host = argc > 2 ? argv[2] : "127.0.0.1";    /* TODO(M4): discovery */
    const char *port = argc > 3 ? argv[3] : default_port;
    int sock, got, n, more;

    snprintf(default_port, sizeof default_port, "%d", DEFAULT_PORT);
    if (argc < 2 || argc > 4 || !name_valid(argv[1])) {
        fprintf(stderr, "usage: %s name [host] [port]\n"
                        "name: 1 to %d letters, digits, _ or -\n", argv[0], MAX_NAME);
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);
    sock = connect_to(host, port);
    if (sock < 0) {
        fprintf(stderr, "cannot connect to %s port %s\n", host, port);
        return 1;
    }
    set_nodelay(sock);
    n = snprintf(msg, sizeof msg, "JOIN %d %s\n", PROTO_VERSION, argv[1]);
    if (send_all(sock, msg, (size_t)n) < 0) {
        perror("send");
        return 1;
    }

    for (;;) {
        fd_set fds;

        FD_ZERO(&fds);
        FD_SET(STDIN_FILENO, &fds);
        FD_SET(sock, &fds);
        /* TODO(M1): timeout so PING goes out every PING_MS. */
        if (select(sock + 1, &fds, NULL, NULL, NULL) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            return 1;
        }

        if (FD_ISSET(sock, &fds)) {
            got = linebuf_read(&from_server, sock);
            while ((more = linebuf_next(&from_server, line)) == 1)
                print_safe(line);
            if (got == 0 || got == -2 || more < 0) {
                fprintf(stderr, "disconnected\n");
                return 1;
            }
        }
        if (FD_ISSET(STDIN_FILENO, &fds)) {
            /* TODO(M3): raw mode and KEYS replace this block. */
            got = linebuf_read(&from_keyboard, STDIN_FILENO);
            while ((more = linebuf_next(&from_keyboard, line)) == 1) {
                n = snprintf(msg, sizeof msg, "%s\n", line);
                if (send_all(sock, msg, (size_t)n) < 0) {
                    perror("send");
                    return 1;
                }
            }
            if (got == 0 || got == -2 || more < 0)
                return 0;
        }
    }
}
