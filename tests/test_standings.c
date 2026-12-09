#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "client/standings.h"

int main(void)
{
    Standings latest = {0};

    standings_update(&latest, 1, "1 2 0:3:12:r 7:0:0:l");
    assert(latest.seq == 2);
    assert(latest.players[0].correct == 3 && latest.players[0].wpm == 12);
    assert(latest.players[0].state == 'r' && latest.players[7].state == 'l');

    standings_update(&latest, 1, "1 2 0:5:12:r");
    standings_update(&latest, 1, "1 1 0:1:12:r");
    standings_update(&latest, 1, "2 3 0:5:12:r");
    standings_update(&latest, 0, "1 3 0:5:12:r");
    assert(latest.seq == 2 && latest.players[0].correct == 3);

    standings_update(&latest, 1, "1 3 0:6:12:r 0:7:12:r");
    standings_update(&latest, 1, "1 3 0:6:12:r 8:0:0:l");
    standings_update(&latest, 1, "1 3 0:6:12:r 1:0:0:");
    standings_update(&latest, 1, "1 3 0:201:12:r");
    standings_update(&latest, 1, "1 3 0:6:999999999999:r");
    standings_update(&latest, 1, "1 3 0:6:12:x");
    standings_update(&latest, 1, "1 3 0:6:12:r ");
    standings_update(&latest, 1, "1 3");
    assert(latest.seq == 2 && latest.players[0].correct == 3);

    standings_update(&latest, 1, "1 4 0:9:20:f");
    assert(latest.seq == 4);
    assert(latest.players[0].state == 'f' && latest.players[7].state == 0);

    latest = (Standings){0};
    standings_update(&latest, 2, "2 1 0:1:10:r");
    assert(latest.seq == 1 && latest.players[0].correct == 1);
    puts("test_standings: ok");
}
