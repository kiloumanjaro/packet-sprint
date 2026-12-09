/* Server: one poll() loop for TCP sessions, UDP and race deadlines. */

#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "common/config.h"
#include "common/datagram.h"
#include "common/net.h"
#include "common/protocol.h"
#include "server/race.h"
#include "server/sentences.h"
#include "server/udp.h"

typedef struct {
    int fd;                     /* -1 = free slot */
    int id;                     /* player id, -1 until JOIN succeeds */
    int dead;                   /* close it at the end of this loop turn */
    long long deadline;         /* dropped if silent until then (now_ms() time) */
    unsigned long long token;
    struct sockaddr_in udp_peer;
    long long udp_deadline;     /* 0 until a valid HELLO, or after it expires */
    char name[MAX_NAME + 1];
    LineBuf in;
    char out[OUT_MAX];
    int out_len;
} Conn;

static Conn conns[MAX_CONNS];
static Race race;
static const char *next_sentence;  /* picked ahead, so race_tick() can copy it in */
static long long standings_due;    /* next STANDINGS time, meaningful only in RACE */
static int standings_seq;

static void conn_flush(Conn *c)
{
    while (c->out_len > 0) {
        ssize_t n = send(c->fd, c->out, c->out_len, 0);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                c->dead = 1;
            return;             /* the rest goes out when poll() says POLLOUT */
        }
        c->out_len -= (int)n;
        memmove(c->out, c->out + n, c->out_len);
    }
}

/* Queues one message. fmt must end in a newline. */
static void conn_send(Conn *c, const char *fmt, ...)
{
    char line[MAX_LINE];
    va_list ap;
    int n;

    if (c->dead)
        return;
    va_start(ap, fmt);
    n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);

    /* A client this far behind is stuck. Dropping it keeps the others on time. */
    if (n < 0 || n >= MAX_LINE || c->out_len + n > OUT_MAX) {
        c->dead = 1;
        return;
    }
    memcpy(c->out + c->out_len, line, n);
    c->out_len += n;
    conn_flush(c);
}

static void conn_fail(Conn *c, const char *code)
{
    conn_send(c, "ERROR %s\n", code);
    c->dead = 1;
}

static int is_player(const Conn *c)
{
    return c->fd >= 0 && c->id >= 0;
}

static int name_taken(const char *name)
{
    for (int i = 0; i < MAX_CONNS; i++)
        if (is_player(&conns[i]) && strcmp(conns[i].name, name) == 0)
            return 1;
    return 0;
}

static void send_player(Conn *to, const Conn *p)
{
    conn_send(to, "PLAYER %d %d %s\n", p->id, race.racers[p->id].ready, p->name);
}

static int make_token(unsigned long long *token)
{
    FILE *f = fopen("/dev/urandom", "rb");
    size_t got;

    if (f == NULL)
        return -1;
    got = fread(token, sizeof *token, 1, f);
    fclose(f);
    return got == 1 ? 0 : -1;
}

static void handle_join(Conn *c, const char *args)
{
    unsigned long long token;
    char *name;
    long version = strtol(args, &name, 10);
    int id = 0;

    if (c->id >= 0) {
        conn_fail(c, "BAD_MESSAGE");
        return;
    }
    if (name == args || version != PROTO_VERSION) {
        conn_fail(c, "VERSION");
        return;
    }
    if (*name != ' ' || !name_valid(name + 1)) {
        conn_fail(c, "BAD_NAME");
        return;
    }
    name++;
    if (name_taken(name)) {
        conn_fail(c, "NAME_TAKEN");
        return;
    }
    while (id < MAX_PLAYERS && race.racers[id].in_use)
        id++;
    if (id == MAX_PLAYERS) {
        conn_fail(c, "FULL");
        return;
    }
    if (make_token(&token) < 0) {
        conn_fail(c, "SERVER");
        return;
    }
    if (race_join(&race, id) < 0) {
        conn_fail(c, "RACE_IN_PROGRESS");
        return;
    }

    c->id = id;
    c->token = token;
    strcpy(c->name, name);      /* fits: name_valid() checked the length */
    printf("%s joined as %d\n", c->name, c->id);

    conn_send(c, "WELCOME %d %016llx\n", c->id, c->token);
    for (int i = 0; i < MAX_CONNS; i++) {
        if (!is_player(&conns[i]))
            continue;
        send_player(&conns[i], c);
        if (&conns[i] != c)
            send_player(c, &conns[i]);
    }
}

static void handle_ready(Conn *c)
{
    if (!race_ready(&race, c->id))
        return;
    printf("%s is ready\n", c->name);
    for (int i = 0; i < MAX_CONNS; i++)
        if (is_player(&conns[i]))
            send_player(&conns[i], c);
}

static void handle_line(Conn *c, const char *line)
{
    const char *args;

    if ((args = proto_args(line, "JOIN")) != NULL)
        handle_join(c, args);
    else if (c->id < 0)
        conn_fail(c, "JOIN_FIRST");
    else if (proto_args(line, "PING") != NULL)
        conn_send(c, "PONG\n");
    else if (proto_args(line, "READY") != NULL)
        handle_ready(c);
    else if ((args = proto_args(line, "KEYS")) != NULL)
        race_keys(&race, c->id, args, now_ms());
    else
        conn_fail(c, "BAD_MESSAGE");
}

static void conn_read(Conn *c)
{
    char line[MAX_LINE];
    int got = linebuf_read(&c->in, c->fd);
    int more = 0;

    if (got == 0 || got == -2) {
        c->dead = 1;
        return;
    }
    while (!c->dead && (more = linebuf_next(&c->in, line)) == 1)
        handle_line(c, line);
    if (!c->dead && more < 0)
        conn_fail(c, "BAD_MESSAGE");
    if (c->id >= 0)             /* bytes sent before JOIN do not buy more time */
        c->deadline = now_ms() + DEAD_MS;
}

static void send_offer(int fd, const struct sockaddr_in *peer, int port)
{
    static const char *const phases[] = {
        [PHASE_LOBBY] = "LOBBY",
        [PHASE_COUNTDOWN] = "COUNTDOWN",
        [PHASE_RACE] = "RACE",
        [PHASE_RESULTS] = "RESULTS"
    };
    char text[MAX_LINE];
    int players = 0;

    for (int i = 0; i < MAX_CONNS; i++)
        players += is_player(&conns[i]) && !conns[i].dead;
    snprintf(text, sizeof text, "OFFER %d %d %d %d %s",
             PROTO_VERSION, port, players, MAX_PLAYERS, phases[race.phase]);
    udp_send(fd, peer, text);
}

static void handle_hello(const char *args, const struct sockaddr_in *peer)
{
    unsigned long long token;
    int id = proto_uint(&args);

    if (id < 0 || id >= MAX_PLAYERS || *args != ' ' ||
        proto_token(args + 1, &token) < 0)
        return;
    for (int i = 0; i < MAX_CONNS; i++) {
        Conn *c = &conns[i];

        if (is_player(c) && !c->dead && c->id == id && c->token == token) {
            c->udp_peer = *peer;
            c->udp_deadline = now_ms() + UDP_STALE_MS;
            return;
        }
    }
}

static void read_udp(int fd, int port)
{
    for (int i = 0; i < UDP_BATCH; i++) {
        char text[MAX_LINE + 1];
        struct sockaddr_in peer;
        const char *args;
        int got = datagram_read(fd, text, &peer);

        if (got < 0)
            break;
        if (got == 0)
            continue;
        if ((args = proto_args(text, "DISCOVER")) != NULL) {
            if (proto_uint(&args) == PROTO_VERSION && *args == '\0')
                send_offer(fd, &peer, port);
        } else if ((args = proto_args(text, "HELLO")) != NULL) {
            handle_hello(args, &peer);
        }
    }
}

static void accept_one(int listener)
{
    int fd = accept(listener, NULL, NULL);

    if (fd < 0)
        return;
    for (int i = 0; i < MAX_CONNS; i++)
        if (conns[i].fd < 0) {
            if (set_nonblocking(fd) < 0)
                break;
            set_nodelay(fd);
            memset(&conns[i], 0, sizeof conns[i]);
            conns[i].fd = fd;
            conns[i].id = -1;
            conns[i].deadline = now_ms() + JOIN_LIMIT_MS;
            return;
        }
    close(fd);
}

/* Closes dead connections. Announcing one can kill another, so repeat until clean. */
static void reap(void)
{
    int again = 1;

    while (again) {
        again = 0;
        for (int i = 0; i < MAX_CONNS; i++) {
            if (conns[i].fd < 0 || !conns[i].dead)
                continue;
            again = 1;
            close(conns[i].fd);
            conns[i].fd = -1;
            conns[i].out_len = 0;
            conns[i].udp_deadline = 0;
            if (conns[i].id < 0)
                continue;
            race_leave(&race, conns[i].id);
            printf("%s left\n", conns[i].name);
            for (int j = 0; j < MAX_CONNS; j++)
                if (is_player(&conns[j]))
                    conn_send(&conns[j], "LEFT %d\n", conns[i].id);
        }
    }
}

static void send_players(const char *line)
{
    for (int i = 0; i < MAX_CONNS; i++)
        if (is_player(&conns[i]))
            conn_send(&conns[i], "%s\n", line);
}

/* Tells every player about the phase race_tick() just entered. */
static void announce_phase(void)
{
    char line[MAX_LINE];
    int order[MAX_PLAYERS];
    int n, len;

    switch (race.phase) {
    case PHASE_COUNTDOWN:
        snprintf(line, sizeof line, "COUNTDOWN %d", COUNTDOWN_MS);
        break;
    case PHASE_RACE:
        snprintf(line, sizeof line, "START %d %s", race.round, race.sentence);
        break;
    case PHASE_RESULTS:
        n = race_ranking(&race, order);
        len = snprintf(line, sizeof line, "RESULTS %d", race.round);
        /* fits: 8 entries of at most "7:2147483647:120000" each */
        for (int i = 0; i < n; i++) {
            const Racer *p = &race.racers[order[i]];
            /* at race_end, not now: the WPM frozen when the race ended */
            int wpm = race_wpm(&race, order[i], race.race_end);

            if (p->finish_ms > 0)
                len += snprintf(line + len, sizeof line - len, " %d:%d:%lld",
                                order[i], wpm, p->finish_ms);
            else
                len += snprintf(line + len, sizeof line - len, " %d:%d:-", order[i], wpm);
        }
        break;
    default:
        snprintf(line, sizeof line, "LOBBY");
        break;
    }
    printf("%s\n", line);
    send_players(line);
}

/* The same snapshot goes over either transport. TCP adds the newline. */
static void standings_text(char *buf, int size, long long now)
{
    /* fits in MAX_LINE: 8 entries of at most " 7:200:99999:r" after the header */
    int len = snprintf(buf, size, "STANDINGS %d %d", race.round, standings_seq);

    for (int id = 0; id < MAX_PLAYERS; id++) {
        const Racer *p = &race.racers[id];

        if (!p->in_use)
            continue;
        len += snprintf(buf + len, size - len, " %d:%d:%d:%c",
                        id, p->typed.correct, race_wpm(&race, id, now),
                        p->finish_ms > 0 ? 'f' : p->left ? 'l' : 'r');
    }
}

static void send_standings(int udp)
{
    char line[MAX_LINE];
    long long now = now_ms();

    standings_seq++;
    standings_text(line, sizeof line, now);
    for (int i = 0; i < MAX_CONNS; i++) {
        Conn *c = &conns[i];

        if (!is_player(c) || c->dead)
            continue;
        if (udp >= 0 && c->udp_deadline > now && udp_send(udp, &c->udp_peer, line) == 0)
            continue;
        conn_send(c, "%s\n", line);
    }
    standings_due = now + TICK_MS;
}

static void expire(void)
{
    long long now = now_ms();

    for (int i = 0; i < MAX_CONNS; i++) {
        Conn *c = &conns[i];

        if (c->fd < 0)
            continue;
        if (c->deadline <= now)
            c->dead = 1;
        if (c->udp_deadline <= now)
            c->udp_deadline = 0;
    }
}

/* Milliseconds until the nearest deadline, or -1 (wait forever) if there is none. */
static int next_timeout(void)
{
    long long now = now_ms();
    int best = race_timeout(&race, now);

    if (race.phase == PHASE_RACE) {
        int left = standings_due > now ? (int)(standings_due - now) : 0;

        if (best < 0 || left < best)
            best = left;
    }
    for (int i = 0; i < MAX_CONNS; i++) {
        const Conn *c = &conns[i];
        long long deadline = c->deadline;
        int left;

        if (c->fd < 0)
            continue;
        if (c->udp_deadline && c->udp_deadline < deadline)
            deadline = c->udp_deadline;
        /* a dead one (killed while announcing) must be reaped now, not at its deadline */
        left = !c->dead && deadline > now ? (int)(deadline - now) : 0;
        if (best < 0 || left < best)
            best = left;
    }
    return best;
}

static int listen_on(int port)
{
    struct sockaddr_in addr;
    int on = 1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0)
        return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(fd, 16) < 0 ||
        set_nonblocking(fd) < 0)
        return -1;
    return fd;
}

int main(int argc, char **argv)
{
    enum { LISTENER, UDP, CLIENTS };
    int port = argc > 1 ? atoi(argv[1]) : DEFAULT_PORT;
    int listener, udp;
    char err[256];

    if (argc > 2 || port < 1 || port > 65535) {
        fprintf(stderr, "usage: %s [port]\n", argv[0]);
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);   /* a vanished client must not kill the server */
    setvbuf(stdout, NULL, _IOLBF, BUFSIZ);
    for (int i = 0; i < MAX_CONNS; i++)
        conns[i].fd = -1;

    srand((unsigned)now_ms());
    if (sentences_load("data/sentences.txt", err, sizeof err) < 0) {
        fprintf(stderr, "%s\n", err);
        return 1;
    }
    next_sentence = sentences_pick();
    listener = listen_on(port);
    if (listener < 0) {
        perror("listen");
        return 1;
    }
    udp = udp_open(port);
    if (udp < 0)
        perror("UDP unavailable; using TCP");
    printf("listening on port %d\n", port);

    for (;;) {
        struct pollfd fds[CLIENTS + MAX_CONNS];

        fds[LISTENER] = (struct pollfd){.fd = listener, .events = POLLIN};
        fds[UDP] = (struct pollfd){.fd = udp, .events = POLLIN};
        for (int i = 0; i < MAX_CONNS; i++) {
            fds[CLIENTS + i].fd = conns[i].fd;    /* poll() skips negative fds */
            fds[CLIENTS + i].events = POLLIN;
            if (conns[i].out_len > 0)
                fds[CLIENTS + i].events |= POLLOUT;
        }

        if (poll(fds, CLIENTS + MAX_CONNS, next_timeout()) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            return 1;
        }

        for (int i = 0; i < MAX_CONNS; i++) {
            if (conns[i].fd < 0)
                continue;
            if (fds[CLIENTS + i].revents & POLLOUT)
                conn_flush(&conns[i]);
            if (!conns[i].dead && (fds[CLIENTS + i].revents & (POLLIN | POLLHUP | POLLERR)))
                conn_read(&conns[i]);
        }
        expire();               /* after reading, so data that already arrived counts */
        reap();                 /* before race_tick(), so a leave counts at once */
        /* Loop: two changes can be due in one turn, and each is announced in order. */
        while (race_tick(&race, next_sentence, now_ms())) {
            announce_phase();
            if (race.phase == PHASE_RACE) {
                next_sentence = sentences_pick();
                standings_due = race.race_start + TICK_MS;
                standings_seq = 0;      /* the round's first STANDINGS has seq 1 */
            }
        }
        if (fds[UDP].revents & (POLLIN | POLLERR))
            read_udp(udp, port);
        if (race.phase == PHASE_RACE && now_ms() >= standings_due)
            send_standings(udp);
        if (fds[LISTENER].revents & POLLIN)
            accept_one(listener);
    }
}
