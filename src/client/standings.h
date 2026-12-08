#ifndef STANDINGS_H
#define STANDINGS_H

#include "common/config.h"

typedef struct {
    int correct;
    int wpm;
    char state;                 /* 0 = absent, r = racing, f = finished, l = left */
} Standing;

typedef struct {
    int seq;
    Standing players[MAX_PLAYERS];
} Standings;

/* Replace the current snapshot only if the whole message is valid and newer. */
void standings_update(Standings *latest, int round, const char *args);

#endif
