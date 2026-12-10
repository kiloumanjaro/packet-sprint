/* Client: discovers a server, joins, receives standings and shows the lobby,
   countdown, sentence and results. With stdout a terminal, all four are live screens
   (ui.c) and the keyboard stays raw: Enter sends READY in the lobby, and during a race
   every key is sent at once as KEYS. With stdout piped it stays plain lines, as the
   tests read: there each line you type is sent as a raw message (try READY).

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

typedef enum { NO_SCREEN, LOBBY_SCREEN, COUNTDOWN_SCREEN, RACE_SCREEN, RESULTS_SCREEN } Screen;

static Screen screen;           /* which live screen is up: no plain printing */
static long long race_start;    /* now_ms() at START */
static long long phase_start;   /* now_ms() when the current screen began */
static int redraw;              /* something on the screen changed */

static int readies[MAX_PLAYERS];    /* by id, from PLAYER */
static int self_ready;          /* we sent READY */
static char notice[MAX_NAME + 64];  /* latest line for the lobby's status line */
static int quiet;               /* PLAYER lines right behind WELCOME set no notice */
static int countdown_ms;        /* from COUNTDOWN */
static int lobby_raw;           /* raw keys in the lobby: Enter is READY */
static char last_left[MAX_NAME + 1];
static Result results[MAX_PLAYERS];
static int result_count;
static int time_up;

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

static int players_here(void)
{
    int n = 0;

    for (int id = 0; id < MAX_PLAYERS; id++)
        n += names[id][0] != '\0';
    return n;
}

static int secs_left(long long total_ms)
{
    long long left = total_ms - (now_ms() - phase_start);

    return left > 0 ? (int)((left + 999) / 1000) : 0;
}

static void draw_screen(void)
{
    switch (screen) {
    case LOBBY_SCREEN: {
        LobbyView v = {
            .names = names, .ready = readies, .self = player_id, .self_ready = self_ready,
            .notice = notice
        };

        ui_lobby(&v);
        break;
    }
    case COUNTDOWN_SCREEN: {
        CountdownView v = {
            .names = names, .self = player_id, .secs = secs_left(countdown_ms)
        };

        ui_countdown(&v);
        break;
    }
    case RACE_SCREEN:
        draw_race();
        break;
    case RESULTS_SCREEN: {
        ResultsView v = {
            .round = standings.round, .sentence = sentence, .names = names, .gone = gone,
            .self = player_id, .results = results, .count = result_count,
            .secs = secs_left(RESULTS_MS), .top_rows = ui_race_top(), .time_up = time_up
        };

        ui_results(&v);
        break;
    }
    case NO_SCREEN:
        break;
    }
    redraw = 0;
}

/* Switches to a live screen, clearing the old one. */
static void show_screen(Screen next)
{
    screen = next;
    phase_start = now_ms();
    ui_clear();
    draw_screen();
}

/* Back to plain lines under the last frame, before anything else is printed. */
static void leave_screen(void)
{
    if (screen == NO_SCREEN)
        return;
    draw_screen();              /* the final picture stays on screen */
    ui_race_end();
    screen = NO_SCREEN;
}

/* One batch of lobby keys: Enter is READY, Ctrl-D quits, everything else is ignored.
   Returns 0, 1 to quit, -1 on a send error. Keys during the countdown are dropped. */
static int send_all(int fd, const char *data, size_t len);

static int lobby_keys(int sock)
{
    char in[64];
    ssize_t r = read(STDIN_FILENO, in, sizeof in);

    if (r < 0)
        return errno == EINTR ? 0 : -1;
    if (r == 0)
        return 1;
    for (int i = 0; i < (int)r; i++) {
        if (in[i] == 4)
            return 1;
        if ((in[i] == '\r' || in[i] == '\n') && screen == LOBBY_SCREEN && !self_ready) {
            self_ready = 1;
            redraw = 1;
            if (send_all(sock, "READY\n", 6) < 0)
                return -1;
        }
    }
    return 0;
}

static void set_notice(const char *fmt, const char *name)
{
    snprintf(notice, sizeof notice, fmt, name);
    redraw = 1;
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

/* Keeps the RESULTS entries for the results screen. Stops at the first one it cannot read. */
static void take_results(const char *args)
{
    char took[8];
    int round, id, wpm, n;

    result_count = 0;
    time_up = 0;
    if (sscanf(args, "%d%n", &round, &n) != 1)
        return;
    for (args += n; result_count < MAX_PLAYERS &&
                    sscanf(args, " %d:%d:%7[0-9-]%n", &id, &wpm, took, &n) == 3; args += n) {
        if (id < 0 || id >= MAX_PLAYERS)
            break;
        results[result_count].id = id;
        results[result_count].wpm = wpm;
        results[result_count].took_ms = took[0] == '-' ? -1 : atol(took);
        if (took[0] == '-' && !gone[id])
            time_up = 1;            /* somebody still racing when it ended */
        result_count++;
    }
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
    int *is_ready = readies;

    if ((args = proto_args(line, "WELCOME")) != NULL) {
        id = proto_uint(&args);
        if (player_id >= 0 || id < 0 || id >= MAX_PLAYERS || *args != ' ' ||
            proto_token(args + 1, &token) < 0)
            return;
        player_id = id;
        print_safe(line);
        quiet = 1;
        if (ui_enabled() && term_raw() == 0) {
            lobby_raw = 1;
            screen = LOBBY_SCREEN;      /* drawn after this batch, once PLAYER has filled it */
            phase_start = now_ms();
            ui_clear();
            redraw = 1;
        }
    } else if ((args = proto_args(line, "PLAYER")) != NULL) {
        if (sscanf(args, "%d %d %13s", &id, &ready, name) != 3 ||   /* 13 = MAX_NAME + 1 */
            id < 0 || id >= MAX_PLAYERS || ready < 0 || ready > 1 || !name_valid(name))
            return;
        if (names[id][0] == '\0') {
            strcpy(names[id], name);    /* fits: name_valid() checked the length */
            if (screen == NO_SCREEN)
                printf("%s joined\n", name);
            else if (!quiet)
                set_notice("%s joined", name);
        }
        if (ready && !is_ready[id]) {
            if (screen == NO_SCREEN)
                printf("%s is ready\n", name);
            else if (!quiet)
                set_notice("%s is ready", name);
        }
        is_ready[id] = ready;
        redraw = 1;
        fflush(stdout);
    } else if ((args = proto_args(line, "LEFT")) != NULL) {
        if (sscanf(args, "%d", &id) != 1 || id < 0 || id >= MAX_PLAYERS ||
            names[id][0] == '\0')
            return;
        snprintf(last_left, sizeof last_left, "%s", names[id]);
        if (screen == RACE_SCREEN || screen == RESULTS_SCREEN) {
            redraw = 1;             /* the row says LEFT */
        } else if (screen != NO_SCREEN) {
            if (players_here() <= 2)
                set_notice("%s left. Waiting for at least one more player", names[id]);
            else
                set_notice("%s left", names[id]);
        } else {
            printf("%s left\n", names[id]);
            fflush(stdout);
        }
        if (racing) {
            gone[id] = 1;
        } else {
            names[id][0] = '\0';
            readies[id] = 0;
            redraw = 1;
        }
    } else if ((args = proto_args(line, "COUNTDOWN")) != NULL) {
        if (sscanf(args, "%d", &ms) != 1 || ms < 0)
            return;
        last_left[0] = '\0';
        if (lobby_raw) {
            countdown_ms = ms;
            show_screen(COUNTDOWN_SCREEN);
        } else {
            printf("Race starts in %d.%d s\n", ms / 1000, ms % 1000 / 100);
            fflush(stdout);
        }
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
        lobby_raw = 0;
        time_up = 0;
        standings_start(&standings, round);
        race_start = now_ms();
        if (raw_mode && ui_enabled()) {     /* drawing typing needs raw keys */
            show_screen(RACE_SCREEN);
            race_start = phase_start;
        } else {
            screen = NO_SCREEN;
            printf("Round %d: ", round);
            print_safe(args);       /* the sentence, spaces kept */
        }
    } else if ((args = proto_args(line, "RESULTS")) != NULL) {
        standings.racing = 0;       /* a late STANDINGS must not change the last frame */
        take_results(args);
        if (ui_enabled() && screen == RACE_SCREEN) {
            raw_mode = 0;
            lobby_raw = 1;          /* stay raw: the lobby needs Enter */
            self_ready = 0;
            show_screen(RESULTS_SCREEN);
            return;
        }
        if (raw_mode) {
            raw_mode = 0;
            term_restore();         /* READY needs line mode back in the lobby */
            if (screen != NO_SCREEN)
                leave_screen();
            else if (!typed_done(&typed, sentence))
                putchar('\n');      /* end the half-typed echo line */
        }
        print_results(args);
    } else if (proto_args(line, "LOBBY") != NULL) {
        Screen before = screen;

        if (raw_mode) {             /* LOBBY without RESULTS: restore anyway */
            raw_mode = 0;
            term_restore();
            leave_screen();
        }
        for (id = 0; id < MAX_PLAYERS; id++) {
            readies[id] = 0;        /* the server resets READY on every return */
            if (gone[id]) {
                gone[id] = 0;
                names[id][0] = '\0';
            }
        }
        racing = 0;
        standings.racing = 0;
        self_ready = 0;
        if (ui_enabled() && player_id >= 0 && term_raw() == 0) {
            lobby_raw = 1;
            if (before == COUNTDOWN_SCREEN && last_left[0] != '\0')
                set_notice("Countdown stopped: %s left", last_left);
            else
                notice[0] = '\0';
            show_screen(LOBBY_SCREEN);
        } else {
            printf("Back in the lobby. Type READY to race again\n");
            fflush(stdout);
        }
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
        if (screen == RACE_SCREEN || screen == COUNTDOWN_SCREEN || screen == RESULTS_SCREEN) {
            /* the clock on screen ticks every second */
            long long tick = phase_start + ((now_ms() - phase_start) / 1000 + 1) * 1000;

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
            quiet = 0;              /* PLAYER lines from here on are real news */
            if (got == 0 || got == -2 || more < 0) {
                leave_screen();
                fprintf(stderr, "disconnected\n");
                return 1;
            }
        }
        if (udp >= 0 && FD_ISSET(udp, &fds))
            read_udp(udp);
        if (FD_ISSET(STDIN_FILENO, &fds)) {
            if (lobby_raw) {
                got = lobby_keys(sock);
                if (got < 0) {
                    perror("send");
                    return 1;
                }
                if (got > 0) {
                    leave_screen();
                    return 0;
                }
            } else if (raw_mode) {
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

        if (screen != NO_SCREEN &&
            (redraw || (now_ms() - phase_start) / 1000 != shown_secs)) {
            draw_screen();
            shown_secs = (now_ms() - phase_start) / 1000;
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
