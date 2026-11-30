#include "server/race.h"

#include <string.h>

int race_join(Race *r, int id)
{
    if (r->phase != PHASE_LOBBY)
        return -1;
    memset(&r->racers[id], 0, sizeof r->racers[id]);
    r->racers[id].in_use = 1;
    return 0;
}

void race_leave(Race *r, int id)
{
    /* TODO(M2): outside the lobby, mark the racer as left instead (PLAN.md section 5). */
    if (r->phase == PHASE_LOBBY)
        memset(&r->racers[id], 0, sizeof r->racers[id]);
}

int race_ready(Race *r, int id)
{
    if (r->phase != PHASE_LOBBY || r->racers[id].ready)
        return 0;
    r->racers[id].ready = 1;
    return 1;
}
