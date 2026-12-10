#ifndef UI_H
#define UI_H

/* The client's screens, drawn with ANSI escape codes. Shared by the race screen (#8)
   and the lobby, countdown and results screens (#15). */

#include "common/config.h"
#include "common/protocol.h"
#include "common/typing.h"

/* Everything the race screen shows. The screen keeps no game state of its own. */
typedef struct {
    int round;
    long long elapsed_ms;               /* since START, by our clock */
    const char *sentence;
    Typed typed;
    const char *wrong;                  /* the typed.wrong keys after the correct part */
    char (*names)[MAX_NAME + 1];        /* by id, "" = nobody */
    const int *gone;                    /* by id, 1 = left during this race */
    const Progress *progress;           /* by id */
    int self;                           /* our id, or -1 */
} RaceView;

/* The lobby: who is there and who is ready. */
typedef struct {
    char (*names)[MAX_NAME + 1];        /* by id, "" = nobody */
    const int *ready;                   /* by id, 1 = ready */
    int self;                           /* our id, or -1 */
    int self_ready;                     /* we pressed Enter */
    const char *notice;                 /* latest "<name> joined" and so on, or "" */
} LobbyView;

/* The countdown: the race screen before the sentence exists. */
typedef struct {
    char (*names)[MAX_NAME + 1];
    int self;
    int secs;                           /* whole seconds left, 3, 2, 1 */
} CountdownView;

/* One line of RESULTS, best first. */
typedef struct {
    int id;
    int wpm;
    long took_ms;                       /* -1 = did not finish */
} Result;

typedef struct {
    int round;
    const char *sentence;
    char (*names)[MAX_NAME + 1];
    const int *gone;                    /* by id, 1 = left during the race */
    int self;
    const Result *results;
    int count;
    int secs;                           /* seconds until the lobby */
    int top_rows;                       /* rows above the rule, so it does not move */
    int time_up;                        /* the time limit ended the race */
} ResultsView;

/* 1 if stdout is a terminal. Otherwise (pipes, tests) the client prints plain lines. */
int ui_enabled(void);

/* Writes one race frame for a terminal width columns wide, with every line cut to
   fit. Returns the length written. *row and *col (from 1) are where the typing
   cursor belongs, *rows is the frame's height. */
int ui_race_frame(char *buf, int size, const RaceView *v, int width,
                  int *row, int *col, int *rows);

/* The other three screens: same layout and same arguments as ui_race_frame, but
   only *rows comes back. Every frame puts the rule on row 5 unless the sentence wraps. */
int ui_lobby_frame(char *buf, int size, const LobbyView *v, int width, int *rows);
int ui_countdown_frame(char *buf, int size, const CountdownView *v, int width, int *rows);
int ui_results_frame(char *buf, int size, const ResultsView *v, int width, int *rows);

void ui_lobby(const LobbyView *v);
void ui_countdown(const CountdownView *v);
void ui_results(const ResultsView *v);
int ui_race_top(void);                  /* rows above the rule in the last race frame */

void ui_clear(void);                    /* blank screen, cursor top left */
void ui_race(const RaceView *v);        /* draw over the previous frame */
void ui_race_end(void);                 /* cursor under the last frame, for plain text,
                                           whichever screen it was */

#endif
