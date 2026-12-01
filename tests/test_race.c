#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "server/race.h"

#define SENTENCE "abcdefghij"
#define T0       1000000LL      /* the made-up clock does not start at 0 */

static int tick(Race *r, long long now)
{
    return race_tick(r, SENTENCE, now);
}

/* Players 0 to n-1 have joined and are ready. */
static Race lobby_of(int n)
{
    Race r = {0};

    for (int i = 0; i < n; i++) {
        assert(race_join(&r, i) == 0);
        assert(race_ready(&r, i) == 1);
    }
    return r;
}

/* The countdown started at T0. */
static Race countdown_of(int n)
{
    Race r = lobby_of(n);

    assert(tick(&r, T0) == 1 && r.phase == PHASE_COUNTDOWN);
    return r;
}

/* The race started at r.race_start. */
static Race race_of(int n)
{
    Race r = countdown_of(n);

    assert(tick(&r, T0 + COUNTDOWN_MS) == 1 && r.phase == PHASE_RACE);
    return r;
}

/* The race ran to the time limit. */
static Race results_of(int n)
{
    Race r = race_of(n);

    assert(tick(&r, r.race_start + RACE_LIMIT_MS) == 1 && r.phase == PHASE_RESULTS);
    return r;
}

static void check_clean_lobby(const Race *r, int players)
{
    int in_use = 0;

    assert(r->phase == PHASE_LOBBY);
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const Racer *p = &r->racers[i];

        in_use += p->in_use;
        assert(!p->left && !p->ready && p->finish_ms == 0);
        assert(p->typed.correct == 0 && p->typed.wrong == 0);
    }
    assert(in_use == players);
}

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

static void test_lobby_waits(void)
{
    Race r = lobby_of(1);

    assert(tick(&r, T0) == 0);              /* one player is not enough */
    assert(race_join(&r, 1) == 0);
    assert(tick(&r, T0) == 0);              /* not everyone is ready */
    race_ready(&r, 1);
    assert(tick(&r, T0) == 1 && r.phase == PHASE_COUNTDOWN);
}

static void test_full_cycle(void)
{
    Race r = lobby_of(2);
    long long now = T0;

    for (int round = 1; round <= 2; round++) {
        long long start;

        assert(tick(&r, now) == 1 && r.phase == PHASE_COUNTDOWN);
        assert(tick(&r, now) == 0);
        assert(tick(&r, now + COUNTDOWN_MS - 1) == 0);
        start = now + COUNTDOWN_MS;
        assert(tick(&r, start) == 1 && r.phase == PHASE_RACE);
        assert(r.round == round && strcmp(r.sentence, SENTENCE) == 0);

        race_keys(&r, 0, "abcde", start + 1000);
        race_keys(&r, 1, "abX\bcdefghij", start + 2000);
        assert(r.racers[0].typed.correct == 5 && r.racers[0].finish_ms == 0);
        assert(r.racers[1].finish_ms == 2000);
        assert(tick(&r, start + 2000) == 0);    /* player 0 is still racing */
        race_keys(&r, 0, "fghij", start + 3000);
        assert(r.racers[0].finish_ms == 3000);

        now = start + 3000;
        assert(tick(&r, now) == 1 && r.phase == PHASE_RESULTS);
        assert(tick(&r, now + RESULTS_MS - 1) == 0);
        now += RESULTS_MS;
        assert(tick(&r, now) == 1);
        check_clean_lobby(&r, 2);

        assert(tick(&r, now) == 0);             /* nobody is ready */
        assert(race_ready(&r, 0) == 1 && race_ready(&r, 1) == 1);
    }
}

static void test_one_change_per_tick(void)
{
    Race r = lobby_of(2);
    long long late = T0 + 1000000;

    assert(tick(&r, T0) == 1 && r.phase == PHASE_COUNTDOWN);
    assert(tick(&r, late) == 1 && r.phase == PHASE_RACE);
    assert(r.race_start == late);           /* the clock starts at START, not before */
    assert(tick(&r, late) == 0);
}

static void test_keys_ignored(void)
{
    Race r = lobby_of(3);
    long long start = T0 + COUNTDOWN_MS;

    race_keys(&r, 0, "abc", T0);                /* LOBBY */
    tick(&r, T0);
    race_keys(&r, 0, "abc", T0 + 1);            /* COUNTDOWN */
    assert(r.racers[0].typed.correct == 0 && r.racers[0].typed.wrong == 0);

    tick(&r, start);
    race_keys(&r, 7, "abc", start + 10);        /* never joined */
    assert(r.racers[7].typed.correct == 0);
    race_leave(&r, 2);
    race_keys(&r, 2, "abc", start + 10);        /* left */
    assert(r.racers[2].typed.correct == 0);
    race_keys(&r, 1, SENTENCE, start + 10);
    race_keys(&r, 1, "\b" SENTENCE, start + 500);   /* already finished */
    assert(r.racers[1].typed.correct == 10 && r.racers[1].finish_ms == 10);

    race_leave(&r, 1);
    race_keys(&r, 0, "a", start + 20);
    assert(r.racers[0].typed.correct == 1);

    r = results_of(2);                          /* RESULTS */
    race_keys(&r, 0, "abc", r.race_start + 10);
    assert(r.racers[0].typed.correct == 0);
}

static void test_finish_at_zero(void)
{
    Race r = race_of(2);

    race_keys(&r, 0, SENTENCE, r.race_start);
    assert(r.racers[0].finish_ms == 1);
}

static void test_time_limit(void)
{
    Race r = race_of(2);
    long long end = r.race_start + RACE_LIMIT_MS;

    race_keys(&r, 0, "abcdefghi", end - 2);
    assert(tick(&r, end - 1) == 0 && r.phase == PHASE_RACE);
    race_keys(&r, 1, "a", end - 1);
    assert(r.racers[1].typed.correct == 1);

    race_keys(&r, 0, "j", end);             /* too late, although tick has not run */
    race_keys(&r, 1, "b", end + 1);
    assert(r.racers[0].finish_ms == 0 && r.racers[0].typed.correct == 9);
    assert(r.racers[1].typed.correct == 1);
    assert(tick(&r, end) == 1 && r.phase == PHASE_RESULTS);

    r = race_of(2);                         /* the last ms still counts */
    race_keys(&r, 0, SENTENCE, end - 1);
    assert(r.racers[0].finish_ms == RACE_LIMIT_MS - 1);
}

static void test_countdown_cancelled(void)
{
    Race r = countdown_of(3);

    race_leave(&r, 2);
    assert(!r.racers[2].in_use);
    assert(tick(&r, T0 + 10) == 0);         /* two are still enough */
    race_leave(&r, 0);
    assert(tick(&r, T0 + 20) == 1);
    check_clean_lobby(&r, 1);
    assert(r.round == 0);

    /* Cancelling wins even when the countdown is over. */
    r = countdown_of(2);
    race_leave(&r, 0);
    assert(tick(&r, T0 + COUNTDOWN_MS) == 1);
    check_clean_lobby(&r, 1);
}

/* Leaving in LOBBY is in test_lobby, in COUNTDOWN in test_countdown_cancelled. */
static void test_leave_in_race(void)
{
    Race r = race_of(3);
    long long now = r.race_start + 1000;

    race_keys(&r, 0, "abc", now);
    race_leave(&r, 0);
    assert(r.racers[0].in_use && r.racers[0].left && r.racers[0].typed.correct == 3);
    race_leave(&r, 1);
    assert(tick(&r, now) == 0);             /* goes on with only one player */
    race_keys(&r, 2, SENTENCE, now);
    assert(tick(&r, now) == 1 && r.phase == PHASE_RESULTS);
    assert(r.racers[0].in_use && r.racers[0].left);     /* kept until LOBBY */
    assert(tick(&r, now + RESULTS_MS) == 1);
    check_clean_lobby(&r, 1);

    /* The last unfinished player leaving ends the race. */
    r = race_of(2);
    race_keys(&r, 0, SENTENCE, now);
    race_leave(&r, 1);
    assert(tick(&r, now) == 1 && r.phase == PHASE_RESULTS);
}

static void test_leave_in_results(void)
{
    Race r = results_of(2);
    long long now = r.phase_start;

    race_leave(&r, 1);
    assert(r.racers[1].in_use && r.racers[1].left);
    assert(tick(&r, now + RESULTS_MS - 1) == 0);
    assert(tick(&r, now + RESULTS_MS) == 1);
    check_clean_lobby(&r, 1);
    assert(race_join(&r, 1) == 0);          /* the id is free again */
}

static void test_everyone_leaves(void)
{
    Race r[] = { lobby_of(2), countdown_of(2), race_of(2), results_of(2) };

    for (int i = 0; i < 4; i++) {
        long long now = r[i].phase_start + 1;

        assert((int)r[i].phase == i);
        race_leave(&r[i], 0);
        race_leave(&r[i], 1);
        assert(tick(&r[i], now) == (i != PHASE_LOBBY));     /* already there */
        check_clean_lobby(&r[i], 0);
        assert(tick(&r[i], now) == 0);
    }

    /* Also when someone had finished before leaving. */
    r[2] = race_of(2);
    race_keys(&r[2], 0, SENTENCE, r[2].race_start + 10);
    race_leave(&r[2], 0);
    race_leave(&r[2], 1);
    assert(tick(&r[2], r[2].race_start + 20) == 1);
    check_clean_lobby(&r[2], 0);
}

static void test_wpm(void)
{
    const char forty[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    Race r = race_of(2);
    long long start = r.race_start;
    long long end = start + RACE_LIMIT_MS;

    race_keys(&r, 0, "abcde", start);
    assert(race_wpm(&r, 0, start) == 0);
    assert(race_wpm(&r, 0, start + 1000) == 60);
    assert(race_wpm(&r, 0, start + 7000) == 8);         /* 8.57 rounded down */
    race_keys(&r, 0, "fghij", start + 4000);
    assert(race_wpm(&r, 0, start + 4000) == 30);
    assert(race_wpm(&r, 0, start + 90000) == 30);       /* frozen */
    assert(tick(&r, end) == 1 && r.phase == PHASE_RESULTS);
    assert(race_wpm(&r, 0, end + 1000) == 30);

    /* A player who left keeps the WPM from when the race ended. */
    r = race_of(2);
    race_keys(&r, 1, "abcde", start + 500);
    race_leave(&r, 1);
    race_keys(&r, 0, SENTENCE, start + 1000);
    assert(tick(&r, start + 1000) == 1 && r.phase == PHASE_RESULTS);
    for (int ms = 0; ms <= RESULTS_MS; ms += 100)
        assert(race_wpm(&r, 1, start + 1000 + ms) == 60);

    /* So does an active player caught by the time limit. */
    r = countdown_of(2);
    assert(race_tick(&r, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", start) == 1);
    race_keys(&r, 0, forty, end - 1);
    assert(tick(&r, end) == 1 && r.racers[0].finish_ms == 0);
    for (int ms = 0; ms <= RESULTS_MS; ms += 100)
        assert(race_wpm(&r, 0, end + ms) == 4);
}

static void test_ranking(void)
{
    Race r = race_of(8);
    long long start = r.race_start;
    int order[MAX_PLAYERS];
    const int want[] = { 6, 3, 5, 2, 4, 7, 0, 1 };

    race_keys(&r, 0, "abc", start + 100);       /* left */
    race_leave(&r, 0);
    race_keys(&r, 1, "abcdefghi", start + 100); /* left, however far they got */
    race_leave(&r, 1);
    race_keys(&r, 2, "abcd", start + 100);      /* active, tied with 4 */
    race_keys(&r, 4, "abcd", start + 200);
    race_keys(&r, 7, "a", start + 100);
    race_keys(&r, 3, SENTENCE, start + 3000);   /* finished, tied with 5 */
    race_keys(&r, 5, SENTENCE, start + 3000);
    race_keys(&r, 6, SENTENCE, start + 2000);
    race_leave(&r, 6);                          /* still a finisher */
    assert(tick(&r, start + RACE_LIMIT_MS) == 1);
    assert(race_ranking(&r, order) == 8);
    assert(memcmp(order, want, sizeof want) == 0);

    memset(&r, 0, sizeof r);
    assert(race_ranking(&r, order) == 0);
    assert(race_join(&r, 2) == 0 && race_join(&r, 5) == 0);
    assert(race_ranking(&r, order) == 2 && order[0] == 2 && order[1] == 5);

    /* The slowest finish still beats an active player with every character correct. */
    r = race_of(2);
    memset(r.sentence, 'a', MAX_SENTENCE);
    r.sentence[MAX_SENTENCE] = '\0';
    r.racers[0].typed.correct = MAX_SENTENCE;
    r.racers[0].typed.wrong = 1;
    r.racers[1].typed.correct = MAX_SENTENCE - 1;
    race_keys(&r, 1, "a", start + RACE_LIMIT_MS - 1);
    assert(r.racers[1].finish_ms == RACE_LIMIT_MS - 1);
    assert(race_ranking(&r, order) == 2 && order[0] == 1 && order[1] == 0);
}

static void test_timeout(void)
{
    Race r = {0};
    long long now;

    assert(race_timeout(&r, T0) == -1);         /* empty lobby */
    r = lobby_of(1);
    assert(race_timeout(&r, T0) == -1);
    r = lobby_of(2);
    assert(race_timeout(&r, T0) == 0);          /* all ready */

    r = countdown_of(2);
    assert(race_timeout(&r, T0) == COUNTDOWN_MS);
    assert(race_timeout(&r, T0 + COUNTDOWN_MS - 1) == 1);
    assert(race_timeout(&r, T0 + COUNTDOWN_MS) == 0);
    assert(race_timeout(&r, T0 + COUNTDOWN_MS + 50) == 0);
    race_leave(&r, 0);
    assert(race_timeout(&r, T0) == 0);          /* cancelled */

    r = race_of(2);
    now = r.race_start;
    assert(race_timeout(&r, now) == RACE_LIMIT_MS);
    assert(race_timeout(&r, now + RACE_LIMIT_MS - 1) == 1);
    assert(race_timeout(&r, now + RACE_LIMIT_MS) == 0);
    race_keys(&r, 0, SENTENCE, now + 10);
    assert(race_timeout(&r, now + 10) == RACE_LIMIT_MS - 10);
    race_keys(&r, 1, SENTENCE, now + 10);
    assert(race_timeout(&r, now + 10) == 0);    /* all finished */

    r = results_of(2);
    now = r.phase_start;
    assert(race_timeout(&r, now) == RESULTS_MS);
    assert(race_timeout(&r, now + RESULTS_MS - 1) == 1);
    assert(race_timeout(&r, now + RESULTS_MS) == 0);
    race_leave(&r, 0);
    race_leave(&r, 1);
    assert(race_timeout(&r, now) == 0);         /* everyone left */
}

static void test_long_sentence(void)
{
    Race r = countdown_of(2);
    char huge[MAX_SENTENCE * 3];

    memset(huge, 'x', sizeof huge - 1);
    huge[sizeof huge - 1] = '\0';
    assert(race_tick(&r, huge, T0 + COUNTDOWN_MS) == 1);
    assert(strlen(r.sentence) == MAX_SENTENCE);
    assert(r.racers[0].in_use == 1 && r.racers[0].left == 0);   /* what follows is intact */
}

int main(void)
{
    test_lobby();
    test_only_in_lobby();
    test_lobby_waits();
    test_full_cycle();
    test_one_change_per_tick();
    test_keys_ignored();
    test_finish_at_zero();
    test_time_limit();
    test_countdown_cancelled();
    test_leave_in_race();
    test_leave_in_results();
    test_everyone_leaves();
    test_wpm();
    test_ranking();
    test_timeout();
    test_long_sentence();
    printf("test_race: ok\n");
    return 0;
}
