/* Client. Working now (M1): joins, shows who joins, is ready or leaves, and keeps the
   connection alive. Each line you type is sent as a raw message (try READY).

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

static char names[MAX_PLAYERS][MAX_NAME + 1];   /* empty = nobody has that id */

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

static void handle_line(const char *line)
{
    const char *args;
    char name[MAX_NAME + 2];
    int id, ready;

    if ((args = proto_args(line, "PLAYER")) != NULL) {
        if (sscanf(args, "%d %d %13s", &id, &ready, name) != 3 ||   /* 13 = MAX_NAME + 1 */
            id < 0 || id >= MAX_PLAYERS || ready < 0 || ready > 1 || !name_valid(name))
            return;
        if (names[id][0] == '\0') {
            strcpy(names[id], name);    /* fits: name_valid() checked the length */
            printf("%s joined\n", name);
        }
        if (ready)
            printf("%s is ready\n", name);
        fflush(stdout);
    } else if ((args = proto_args(line, "LEFT")) != NULL) {
        if (sscanf(args, "%d", &id) != 1 || id < 0 || id >= MAX_PLAYERS ||
            names[id][0] == '\0')
            return;
        printf("%s left\n", names[id]);
        fflush(stdout);
        names[id][0] = '\0';            /* TODO(M2): mid-race, keep it until LOBBY */
    } else if (proto_args(line, "PONG") == NULL) {
        print_safe(line);
    }
}

int main(int argc, char **argv)
{
    static LineBuf from_server, from_keyboard;
    char line[MAX_LINE], msg[MAX_LINE + 1], default_port[8];
    const char *host = argc > 2 ? argv[2] : "127.0.0.1";    /* TODO(M4): discovery */
    const char *port = argc > 3 ? argv[3] : default_port;
    long long last_heard, next_ping;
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

    last_heard = now_ms();
    next_ping = last_heard + PING_MS;
    for (;;) {
        fd_set fds;
        struct timeval tv;
        long long wait = next_ping;

        if (last_heard + DEAD_MS < wait)
            wait = last_heard + DEAD_MS;
        wait -= now_ms();
        if (wait < 0)
            wait = 0;
        tv.tv_sec = wait / 1000;
        tv.tv_usec = wait % 1000 * 1000;

        FD_ZERO(&fds);
        FD_SET(STDIN_FILENO, &fds);
        FD_SET(sock, &fds);
        if (select(sock + 1, &fds, NULL, NULL, &tv) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            return 1;
        }

        if (FD_ISSET(sock, &fds)) {
            got = linebuf_read(&from_server, sock);
            if (got > 0)
                last_heard = now_ms();
            while ((more = linebuf_next(&from_server, line)) == 1)
                handle_line(line);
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

        if (now_ms() - last_heard >= DEAD_MS) {
            fprintf(stderr, "server not responding\n");
            return 1;
        }
        if (now_ms() >= next_ping) {
            if (send_all(sock, "PING\n", 5) < 0) {
                perror("send");
                return 1;
            }
            next_ping = now_ms() + PING_MS;
        }
    }
}
