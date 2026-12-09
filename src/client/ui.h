#ifndef UI_H
#define UI_H

/* The client's screens, drawn with ANSI escape codes. Shared by the race screen (#8)
   and the lobby, countdown and results screens (#15). */

#include "common/config.h"
#include "common/typing.h"

/* One player's line of the latest STANDINGS. */
typedef struct {
    int correct;
    int wpm;
    char state;                         /* 0 = no entry yet, r racing, f finished, l left */
} Progress;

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

/* 1 if stdout is a terminal. Otherwise (pipes, tests) the client prints plain lines. */
int ui_enabled(void);

/* Writes one race frame for a terminal width columns wide, with every line cut to
   fit. Returns the length written. *row and *col (from 1) are where the typing
   cursor belongs, *rows is the frame's height. */
int ui_race_frame(char *buf, int size, const RaceView *v, int width,
                  int *row, int *col, int *rows);

void ui_clear(void);                    /* blank screen, cursor top left */
void ui_race(const RaceView *v);        /* draw over the previous frame */
void ui_race_end(void);                 /* cursor under the last frame, for plain text */

#endif
