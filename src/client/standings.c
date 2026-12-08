#include "client/standings.h"

#include "common/protocol.h"

void standings_update(Standings *latest, int round, const char *args)
{
    Standings next = {0};

    if (round <= 0 || proto_uint(&args) != round || *args++ != ' ')
        return;
    next.seq = proto_uint(&args);
    if (next.seq <= latest->seq || *args != ' ')
        return;

    while (*args == ' ') {
        int id, correct, wpm;
        char state;

        args++;
        id = proto_uint(&args);
        if (id < 0 || id >= MAX_PLAYERS || next.players[id].state || *args++ != ':')
            return;
        correct = proto_uint(&args);
        if (correct < 0 || correct > MAX_SENTENCE || *args++ != ':')
            return;
        wpm = proto_uint(&args);
        if (wpm < 0 || *args++ != ':')
            return;
        state = *args;
        if (state != 'r' && state != 'f' && state != 'l')
            return;
        args++;
        next.players[id] = (Standing){.correct = correct, .wpm = wpm, .state = state};
    }
    if (*args == '\0')
        *latest = next;
}
