#ifndef CONFIG_H
#define CONFIG_H

/* Every tunable number in the project. docs/PROTOCOL.md explains the wire ones. */

#define PROTO_VERSION   1
#define DEFAULT_PORT    13700   /* the same number for TCP and UDP */

#define MIN_PLAYERS     2
#define MAX_PLAYERS     8
#define MAX_CONNS       12      /* players + a few sockets that have not sent JOIN yet */
#define MAX_NAME        12
#define MAX_SENTENCE    200
#define MAX_SENTENCES   64
#define MAX_WRONG       20      /* mistakes a player can pile up before backspacing */
#define MAX_LINE        512     /* one TCP message, newline included */
#define OUT_MAX         8192    /* unsent bytes per client before the server drops it */

/* The Makefile shortens these three for the race tests. */
#ifndef COUNTDOWN_MS
#define COUNTDOWN_MS    3000
#endif
#ifndef RACE_LIMIT_MS
#define RACE_LIMIT_MS   120000
#endif
#ifndef RESULTS_MS
#define RESULTS_MS      8000
#endif
#define TICK_MS         100     /* how often STANDINGS go out during a race */
#define HELLO_MS        1000    /* client sends UDP HELLO this often */
#define UDP_STALE_MS    3000    /* no HELLO for this long = send STANDINGS over TCP */
#define DISCOVERY_MS    1000    /* how long to wait for an OFFER */
#define UDP_BATCH       32      /* datagrams per loop turn, so TCP and timers get a turn */

/* The client's screens */
#define SCREEN_MAX      80      /* wider terminals still get an 80-column layout */
#define BAR             20      /* characters in a progress bar */
#define ROW_MAX         52      /* widest player row, also the rule under the typing */
#define FRAME_MAX       8192    /* one drawn screen, escape codes included */

/* The Makefile shortens these three for the timeout tests. */
#ifndef JOIN_LIMIT_MS
#define JOIN_LIMIT_MS   5000    /* a new connection must send JOIN within this */
#endif
#ifndef PING_MS
#define PING_MS         5000    /* client sends PING this often */
#endif
#ifndef DEAD_MS
#define DEAD_MS         15000   /* silent this long = treated as disconnected */
#endif

#endif
