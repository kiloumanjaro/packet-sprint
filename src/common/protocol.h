#ifndef PROTOCOL_H
#define PROTOCOL_H

/* Read a nonnegative decimal int, advancing past its digits, or return -1. */
int proto_uint(const char **text);

/* Read exactly 16 hex digits and nothing else. */
int proto_token(const char *text, unsigned long long *token);

/* The message list is docs/PROTOCOL.md. Change that file and this code together. */

#include "common/config.h"

/* If line is the message called verb, returns its arguments ("" if it has none).
   Otherwise NULL. Argument spaces are kept, because in KEYS a space is a keystroke. */
const char *proto_args(const char *line, const char *verb);

/* 1 to MAX_NAME letters, digits, '_' or '-'. Anything else could carry terminal
   escape codes onto other players' screens. */
int name_valid(const char *name);

/* One player's entry in the latest STANDINGS. */
typedef struct {
    int correct;
    int wpm;
    char state;                         /* 0 = no entry yet, r racing, f finished, l left */
} Progress;

/* The client's view of STANDINGS. Kept here so the TCP and UDP copies (M4) follow
   one rule, and so the rule can be tested. */
typedef struct {
    int round;                          /* from START */
    int racing;                         /* from START until RESULTS or LOBBY */
    int seq;                            /* newest taken this round */
    Progress players[MAX_PLAYERS];      /* by id */
} Standings;

/* At START: clears the players and the seq. */
void standings_start(Standings *s, int round);

/* args: "<round> <seq> <id:correct:wpm:state>...". Taken whole or not at all, and
   only during a race, for its round, with seq higher than the last one taken: UDP
   may reorder or delay them. Returns 1 if taken. */
int standings_take(Standings *s, const char *args);

#endif
