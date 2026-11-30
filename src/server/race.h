#ifndef RACE_H
#define RACE_H

#include "common/config.h"
#include "common/typing.h"

/* The game rules, with no sockets and no clock of their own. Time comes in as now
   (from now_ms()), so tests can run a whole race without waiting. */

typedef enum { PHASE_LOBBY, PHASE_COUNTDOWN, PHASE_RACE, PHASE_RESULTS } Phase;

typedef struct {
    int in_use;             /* stays set for a player who leaves mid-race */
    int left;
    int ready;
    Typed typed;
    long long finish_ms;    /* time taken, 0 = not finished */
} Racer;

typedef struct {
    Phase phase;
    long long phase_start;
    int round;
    char sentence[MAX_SENTENCE + 1];
    Racer racers[MAX_PLAYERS];  /* index = player id */
} Race;

/* TODO(M1): lobby half: race_join, race_leave, race_ready.
   TODO(M2): the rest. The rules are in PLAN.md section 5. Tests: tests/test_race.c. */
int  race_join(Race *r, int id);        /* 0, or -1 if not in the lobby */
void race_leave(Race *r, int id, long long now);
void race_ready(Race *r, int id, long long now);
void race_keys(Race *r, int id, const char *keys, long long now);

/* Moves to the next phase if its time has come. Returns 1 if the phase changed.
   next_sentence is copied in when a race starts. */
int  race_tick(Race *r, const char *next_sentence, long long now);

/* Milliseconds until race_tick() must run next, or -1 for "no timer". This is what
   poll() gets as its timeout. */
int  race_timeout(const Race *r, long long now);

int  race_wpm(const Race *r, int id, long long now);

#endif
