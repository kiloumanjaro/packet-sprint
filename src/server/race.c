#include "server/race.h"

#include <stdio.h>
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
    if (r->phase == PHASE_LOBBY || r->phase == PHASE_COUNTDOWN)
        memset(&r->racers[id], 0, sizeof r->racers[id]);
    else
        r->racers[id].left = 1;
}

int race_ready(Race *r, int id)
{
    if (r->phase != PHASE_LOBBY || r->racers[id].ready)
        return 0;
    r->racers[id].ready = 1;
    return 1;
}

void race_keys(Race *r, int id, const char *keys, long long now)
{
    Racer *p = &r->racers[id];
    long long elapsed = now - r->race_start;

    if (r->phase != PHASE_RACE || elapsed >= RACE_LIMIT_MS)
        return;
    if (!p->in_use || p->left || p->finish_ms > 0)
        return;
    for (; *keys != '\0'; keys++)
        typed_key(&p->typed, r->sentence, *keys);
    if (typed_done(&p->typed, r->sentence))
        p->finish_ms = elapsed > 0 ? elapsed : 1;   /* 0 means not finished */
}

/* How long the current phase may last, or -1 for no limit. */
static int phase_limit(Phase phase)
{
    switch (phase) {
    case PHASE_COUNTDOWN: return COUNTDOWN_MS;
    case PHASE_RACE:      return RACE_LIMIT_MS;
    case PHASE_RESULTS:   return RESULTS_MS;
    default:              return -1;
    }
}

/* The phase we should be in at this moment. The same as r->phase if no change is due. */
static Phase next_phase(const Race *r, long long now)
{
    int timed_out = now - r->phase_start >= phase_limit(r->phase);
    int present = 0, ready = 0, unfinished = 0;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        const Racer *p = &r->racers[i];

        if (!p->in_use || p->left)
            continue;
        present++;
        ready += p->ready;
        unfinished += p->finish_ms == 0;
    }
    if (present == 0)
        return PHASE_LOBBY;

    switch (r->phase) {
    case PHASE_LOBBY:
        return present >= MIN_PLAYERS && ready == present ? PHASE_COUNTDOWN : PHASE_LOBBY;
    case PHASE_COUNTDOWN:
        if (present < MIN_PLAYERS)
            return PHASE_LOBBY;
        return timed_out ? PHASE_RACE : PHASE_COUNTDOWN;
    case PHASE_RACE:
        return unfinished == 0 || timed_out ? PHASE_RESULTS : PHASE_RACE;
    case PHASE_RESULTS:
        return timed_out ? PHASE_LOBBY : PHASE_RESULTS;
    }
    return r->phase;
}

static void reset_racers(Race *r)
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Racer *p = &r->racers[i];
        int stays = p->in_use && !p->left;

        memset(p, 0, sizeof *p);
        p->in_use = stays;
    }
}

int race_tick(Race *r, const char *next_sentence, long long now)
{
    Phase next = next_phase(r, now);

    if (next == r->phase)
        return 0;
    r->phase = next;
    r->phase_start = now;
    if (next == PHASE_LOBBY) {
        reset_racers(r);
    } else if (next == PHASE_RACE) {
        r->round++;
        r->race_start = now;
        snprintf(r->sentence, sizeof r->sentence, "%s", next_sentence);
    } else if (next == PHASE_RESULTS) {
        r->race_end = now;
    }
    return 1;
}

int race_timeout(const Race *r, long long now)
{
    if (next_phase(r, now) != r->phase)
        return 0;
    if (r->phase == PHASE_LOBBY)
        return -1;
    return (int)(r->phase_start + phase_limit(r->phase) - now);
}

int race_wpm(const Race *r, int id, long long now)
{
    const Racer *p = &r->racers[id];
    long long elapsed = (r->phase == PHASE_RESULTS ? r->race_end : now) - r->race_start;

    if (p->finish_ms > 0)
        elapsed = p->finish_ms;
    if (elapsed <= 0)
        return 0;
    return (int)(p->typed.correct * 12000 / elapsed);
}

/* Lower is better. The ranges cannot overlap: a finish is under RACE_LIMIT_MS and
   correct is at most MAX_SENTENCE. */
static long long rank_score(const Racer *p)
{
    if (p->finish_ms > 0)
        return p->finish_ms;
    if (!p->left)
        return RACE_LIMIT_MS + MAX_SENTENCE - p->typed.correct;
    return RACE_LIMIT_MS + MAX_SENTENCE + 1;
}

int race_ranking(const Race *r, int order[MAX_PLAYERS])
{
    int count = 0;

    for (int id = 0; id < MAX_PLAYERS; id++) {
        int at = count;

        if (!r->racers[id].in_use)
            continue;
        /* Strictly greater, so on a tie the lower id stays first. */
        while (at > 0 && rank_score(&r->racers[order[at - 1]]) > rank_score(&r->racers[id])) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = id;
        count++;
    }
    return count;
}
