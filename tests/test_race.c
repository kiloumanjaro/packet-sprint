#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "server/race.h"

static void test_lobby(void)
{
    Race r = {0};

    assert(race_join(&r, 3) == 0);
    assert(r.racers[3].in_use && !r.racers[3].ready);
    assert(race_ready(&r, 3) == 1);
    assert(race_ready(&r, 3) == 0);         /* already ready */

    race_leave(&r, 3);
    assert(!r.racers[3].in_use);
    assert(race_join(&r, 3) == 0);          /* a new player does not inherit it */
    assert(!r.racers[3].ready);
}

static void test_only_in_lobby(void)
{
    Race r = {0};

    assert(race_join(&r, 0) == 0);
    r.phase = PHASE_RACE;
    assert(race_join(&r, 1) == -1 && !r.racers[1].in_use);
    assert(race_ready(&r, 0) == 0 && !r.racers[0].ready);
}

int main(void)
{
    test_lobby();
    test_only_in_lobby();
    printf("test_race: ok\n");
    return 0;
}
