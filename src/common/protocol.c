#include "common/protocol.h"

#include <string.h>

#include "common/config.h"

const char *proto_args(const char *line, const char *verb)
{
    size_t n = strlen(verb);

    if (strncmp(line, verb, n) != 0)
        return NULL;
    if (line[n] == '\0')
        return line + n;
    if (line[n] == ' ')
        return line + n + 1;
    return NULL;
}

int name_valid(const char *name)
{
    size_t n = strspn(name, "abcdefghijklmnopqrstuvwxyz"
                            "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");

    return n >= 1 && n <= MAX_NAME && name[n] == '\0';
}

/* Digits only, at most 9 of them so nothing from the network overflows an int, and
   no leading zero, as the server's %d never sends one. Returns -1 if none of that. */
static int read_number(const char **p)
{
    int value = 0, digits = 0, zero = **p == '0';

    while (**p >= '0' && **p <= '9' && digits < 9) {
        value = value * 10 + (*(*p)++ - '0');
        digits++;
    }
    if (digits == 0 || (**p >= '0' && **p <= '9') || (zero && digits > 1))
        return -1;
    return value;
}

void standings_start(Standings *s, int round)
{
    memset(s, 0, sizeof *s);
    s->round = round;
    s->racing = 1;
}

int standings_take(Standings *s, const char *args)
{
    Progress next[MAX_PLAYERS] = {{0}};
    int round = read_number(&args), seq;

    if (!s->racing || round != s->round || round <= 0 || *args++ != ' ')
        return 0;
    seq = read_number(&args);
    if (seq <= s->seq)
        return 0;
    while (*args == ' ') {
        int id, correct, wpm;

        args++;
        if ((id = read_number(&args)) < 0 || id >= MAX_PLAYERS || next[id].state ||
            *args++ != ':' || (correct = read_number(&args)) < 0 ||
            correct > MAX_SENTENCE || *args++ != ':' ||
            (wpm = read_number(&args)) < 0 || *args++ != ':' ||
            (*args != 'r' && *args != 'f' && *args != 'l'))
            return 0;
        next[id] = (Progress){.correct = correct, .wpm = wpm, .state = *args++};
    }
    if (*args != '\0')
        return 0;
    memcpy(s->players, next, sizeof next);
    s->seq = seq;
    return 1;
}
