/* Client: discovers a server, joins, receives standings and shows the lobby,
   countdown, sentence and results. In the
   lobby each line you type is sent as a raw message (try READY). During a race the
   terminal goes raw and every key is sent at once as KEYS. On a terminal the race
   is a live screen (ui.c); with stdout piped it stays plain lines, as the tests read.

   The client uses select() although the server uses poll(): the macOS manual says
   poll() does not support devices, and the keyboard is a device. */

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "client/term.h"
#include "client/udp.h"
#include "client/ui.h"
#include "common/config.h"
#include "common/net.h"
#include "common/protocol.h"
#include "common/typing.h"

static char names[MAX_PLAYERS][MAX_NAME + 1];   /* empty = nobody has that id */
static int gone[MAX_PLAYERS];   /* left mid-race: name kept for RESULTS, cleared at LOBBY */
static int racing;              /* between START and LOBBY */
static unsigned long long token;    /* from WELCOME, sent in HELLO */

static LineBuf from_keyboard;   /* file scope: START throws away a half-typed line */
static char sentence[MAX_SENTENCE + 1];
static Typed typed;             /* must see exactly the bytes sent in KEYS */
static int raw_mode;            /* raw keys during a race; 0 = line mode */
static char wrong_keys[MAX_WRONG];  /* what typed.wrong counts, for the screen */

static int player_id = -1;      /* from WELCOME, marks our row */
static Standings standings;

static int screen;              /* the race screen is up: no plain printing */
static long long race_start;    /* now_ms() at START */
static int redraw;              /* something on the screen changed */

static void draw_race(void)
{
    RaceView v = {
        .round = standings.round, .elapsed_ms = now_ms() - race_start,
        .sentence = sentence, .typed = typed, .wrong = wrong_keys, .names = names,
        .gone = gone, .progress = standings.players, .self = player_id
    };

    ui_race(&v);
    redraw = 0;
}

/* Back to plain lines under the last frame, before anything else is printed. */
static void leave_screen(void)
{
    if (!screen)
        return;
    draw_race();                /* the final picture stays on screen */
    ui_race_end();
    screen = 0;
}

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

/* One batch of raw keys: read what is waiting, filter, apply to the local Typed,
   echo what changed, and send everything kept as one KEYS message.
   Returns 0, 1 on stdin closed, -1 on a send error.
   shortcut: an escape sequence split across two reads leaks its tail as keys;
   upgrade to a filter that keeps state between reads if arrows ever misfire in play. */
static int race_keys(int sock)
{
    char in[64], kept[64], msg[72];
    int i = 0, n = 0, j, was_done = typed_done(&typed, sentence);
    ssize_t r = read(STDIN_FILENO, in, sizeof in);

    if (r < 0)
        return errno == EINTR ? 0 : -1;
    if (r == 0)
        return 1;
    while (i < (int)r) {
        unsigned char b = (unsigned char)in[i++];

        if (b == 27) {              /* ESC [ A and friends: drop the whole sequence */
            if (i < (int)r && (in[i] == '[' || in[i] == 'O')) {
                for (i++; i < (int)r && (unsigned char)in[i] < '@'; i++)
                    ;               /* parameter bytes, as in ESC [ 1 ; 5 C */
                if (i < (int)r)
                    i++;            /* the final byte */
            } else if (i < (int)r) {
                i++;                /* Alt-key: ESC then one byte */
            }
        } else if (b == 127 || b == 8) {
            kept[n++] = KEY_BACKSPACE;
        } else if (b >= ' ' && b <= '~') {
            kept[n++] = (char)b;
        }
    }
    if (n == 0 || was_done)         /* finished players send no more KEYS */
        return 0;
    for (j = 0; j < n; j++) {
        Typed before = typed;

        typed_key(&typed, sentence, kept[j]);
        if (typed.correct == before.correct && typed.wrong == before.wrong)
            continue;               /* ignored key: the server ignores it too */
        if (typed.wrong > before.wrong)
            wrong_keys[before.wrong] = kept[j];
        if (screen)
            redraw = 1;
        else if (kept[j] == KEY_BACKSPACE)
            fputs("\b \b", stdout);
        else
            putchar(kept[j]);       /* wrong keys show too, until backspaced */
    }
    if (!screen && typed_done(&typed, sentence))
        printf("\nFinished, waiting for the others\n");
    fflush(stdout);
    memcpy(msg, "KEYS ", 5);        /* fits: 5 + 64 + 1 <= sizeof msg */
    memcpy(msg + 5, kept, (size_t)n);
    msg[5 + n] = '\n';
    return send_all(sock, msg, (size_t)n + 6);
}

/* "1 0:62:11400 1:0:-" becomes "Round 1 results: 1. ana 62 wpm 11.4 s, 2. ben 0 wpm
   did not finish". Stops at the first entry it cannot read. */
static void print_results(const char *args)
{
    char took[8];
    int round, id, wpm, n, place = 1;

    if (sscanf(args, "%d%n", &round, &n) != 1)
        return;
    printf("Round %d results:", round);
    for (args += n; sscanf(args, " %d:%d:%7[0-9-]%n", &id, &wpm, took, &n) == 3; args += n) {
        long ms = atol(took);

        if (id < 0 || id >= MAX_PLAYERS)
            break;
        printf("%s %d. %s %d wpm ", place > 1 ? "," : "", place,
               names[id][0] != '\0' ? names[id] : "?", wpm);
        if (took[0] == '-')
            printf("did not finish");
        else
            printf("%ld.%ld s", ms / 1000, ms % 1000 / 100);
        place++;
    }
    putchar('\n');
    fflush(stdout);
}

static void handle_line(const char *line)
{
    const char *args;
    char name[MAX_NAME + 2];
    int id, ready, ms, round;

    if ((args = proto_args(line, "WELCOME")) != NULL) {
        id = proto_uint(&args);
        if (player_id >= 0 || id < 0 || id >= MAX_PLAYERS || *args != ' ' ||
            proto_token(args + 1, &token) < 0)
            return;
        player_id = id;
        print_safe(line);
    } else if ((args = proto_args(line, "PLAYER")) != NULL) {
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
        if (screen) {
            redraw = 1;             /* the row says LEFT */
        } else {
            printf("%s left\n", names[id]);
            fflush(stdout);
        }
        if (racing)
            gone[id] = 1;
        else
            names[id][0] = '\0';
    } else if ((args = proto_args(line, "COUNTDOWN")) != NULL) {
        if (sscanf(args, "%d", &ms) != 1 || ms < 0)
            return;
        printf("Race starts in %d.%d s\n", ms / 1000, ms % 1000 / 100);
        fflush(stdout);
    } else if ((args = proto_args(line, "START")) != NULL) {
        round = proto_uint(&args);
        if (round <= 0 || *args != ' ')
            return;
        args++;
        racing = 1;
        snprintf(sentence, sizeof sentence, "%s", args);
        memset(&typed, 0, sizeof typed);
        from_keyboard.len = 0;
        raw_mode = term_raw() == 0;     /* -1: stdin is a pipe, stay in line mode */
        standings_start(&standings, round);
        race_start = now_ms();
        screen = raw_mode && ui_enabled();  /* drawing typing needs raw keys */
        if (screen) {
            ui_clear();
            draw_race();
        } else {
            printf("Round %d: ", round);
            print_safe(args);       /* the sentence, spaces kept */
        }
    } else if ((args = proto_args(line, "RESULTS")) != NULL) {
        standings.racing = 0;       /* a late STANDINGS must not change the last frame */
        if (raw_mode) {
            raw_mode = 0;
            term_restore();         /* READY needs line mode back in the lobby */
            if (screen)
                leave_screen();
            else if (!typed_done(&typed, sentence))
                putchar('\n');      /* end the half-typed echo line */
        }
        print_results(args);
    } else if (proto_args(line, "LOBBY") != NULL) {
        if (raw_mode) {             /* LOBBY without RESULTS: restore anyway */
            raw_mode = 0;
            term_restore();
            leave_screen();
        }
        for (id = 0; id < MAX_PLAYERS; id++)
            if (gone[id]) {
                gone[id] = 0;
                names[id][0] = '\0';
            }
        racing = 0;
        standings.racing = 0;
        printf("Back in the lobby. Type READY to race again\n");
        fflush(stdout);
    } else if ((args = proto_args(line, "STANDINGS")) != NULL) {
        if (standings_take(&standings, args))
            redraw = 1;
    } else if (proto_args(line, "PONG") == NULL) {
        leave_screen();             /* an ERROR, say: keep it readable */
        print_safe(line);
    }
}

static void read_udp(int fd)
{
    for (int i = 0; i < UDP_BATCH; i++) {
        char text[MAX_LINE + 1];
        const char *args;
        int got = udp_read(fd, text);

        if (got < 0)
            break;
        if (got == 1 && (args = proto_args(text, "STANDINGS")) != NULL &&
            standings_take(&standings, args))
            redraw = 1;
    }
}

int main(int argc, char **argv)
{
    static LineBuf from_server;
    char line[MAX_LINE], msg[MAX_LINE + 1], port_text[8], host_text[INET_ADDRSTRLEN];
    const char *pos[3], *host, *port;
    long long last_heard, next_ping, next_hello = 0, shown_secs = -1;
    int sock, udp = -1, got, n, more, nfds;
    int count = 0, tcp_only = 0, options = 1, not_found = 0;

    for (int i = 1; i < argc; i++) {
        if (options && strcmp(argv[i], "--") == 0)
            options = 0;
        else if (options && strcmp(argv[i], "--tcp") == 0)
            tcp_only = 1;
        else if (count < 3)
            pos[count++] = argv[i];
        else {
            count = -1;
            break;
        }
    }
    if (count < 1 || !name_valid(pos[0])) {
        fprintf(stderr, "usage: %s [--tcp] name [host] [port]\n"
                        "name: 1 to %d letters, digits, _ or -\n", argv[0], MAX_NAME);
        return 1;
    }
    snprintf(port_text, sizeof port_text, "%d", DEFAULT_PORT);
    host = count > 1 ? pos[1] : "127.0.0.1";
    port = count > 2 ? pos[2] : port_text;
    if (count == 1 && !tcp_only) {
        struct sockaddr_in peer;

        /* No OFFER (UDP blocked, or the server could not open it): try this machine,
           as the client did before discovery. */
        if (udp_discover(DEFAULT_PORT, &peer) == 0 &&
            inet_ntop(AF_INET, &peer.sin_addr, host_text, sizeof host_text)) {
            host = host_text;
            snprintf(port_text, sizeof port_text, "%u", (unsigned)ntohs(peer.sin_port));
        } else {
            not_found = 1;
        }
    }
    signal(SIGPIPE, SIG_IGN);
    sock = connect_to(host, port);
    if (sock < 0) {
        fprintf(stderr, "cannot connect to %s port %s\n", host, port);
        if (not_found)
            fprintf(stderr, "no server found on the network; try %s %s <server-address>\n",
                    argv[0], pos[0]);
        return 1;
    }
    if (sock >= FD_SETSIZE) {
        fprintf(stderr, "TCP socket out of select() range\n");
        return 1;
    }
    set_nodelay(sock);
    if (!tcp_only) {
        udp = udp_open(sock);
        if (udp >= FD_SETSIZE) {
            close(udp);
            udp = -1;
        }
    }
    nfds = (udp > sock ? udp : sock) + 1;
    n = snprintf(msg, sizeof msg, "JOIN %d %s\n", PROTO_VERSION, pos[0]);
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
        if (udp >= 0 && player_id >= 0 && next_hello < wait)
            wait = next_hello;
        if (screen) {               /* the clock on screen ticks every second */
            long long tick = race_start + ((now_ms() - race_start) / 1000 + 1) * 1000;

            if (tick < wait)
                wait = tick;
        }
        wait -= now_ms();
        if (wait < 0)
            wait = 0;
        tv.tv_sec = wait / 1000;
        tv.tv_usec = wait % 1000 * 1000;

        FD_ZERO(&fds);
        FD_SET(STDIN_FILENO, &fds);
        FD_SET(sock, &fds);
        if (udp >= 0)
            FD_SET(udp, &fds);
        if (select(nfds, &fds, NULL, NULL, &tv) < 0) {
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
                leave_screen();
                fprintf(stderr, "disconnected\n");
                return 1;
            }
        }
        if (udp >= 0 && FD_ISSET(udp, &fds))
            read_udp(udp);
        if (FD_ISSET(STDIN_FILENO, &fds)) {
            if (raw_mode) {
                got = race_keys(sock);
                if (got < 0) {
                    perror("send");
                    return 1;
                }
                if (got > 0) {
                    leave_screen();
                    return 0;
                }
            } else {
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

        if (screen && (redraw || (now_ms() - race_start) / 1000 != shown_secs)) {
            draw_race();
            shown_secs = (now_ms() - race_start) / 1000;
        }
        if (now_ms() - last_heard >= DEAD_MS) {
            leave_screen();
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
        if (udp >= 0 && player_id >= 0 && now_ms() >= next_hello) {
            udp_hello(udp, player_id, token);
            next_hello = now_ms() + HELLO_MS;
        }
    }
}
