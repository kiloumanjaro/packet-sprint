/* The race screen as text: every line fits the width, and the hard cases from #8
   (8 players, 200 characters, 12-letter names, mistakes) all show. */

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "client/ui.h"

static char names[MAX_PLAYERS][MAX_NAME + 1];
static int gone[MAX_PLAYERS];
static Progress progress[MAX_PLAYERS];

/* The frame with escape codes removed, split into lines. Returns the line count. */
static int visible(const char *frame, char lines[][128], int max)
{
    int n = 0, len = 0;

    for (const char *p = frame; *p != '\0'; p++) {
        if (*p == '\033') {
            assert(*++p == '[');        /* every code here is ESC [ ... final byte */
            while (*++p < '@' || *p > '~')
                assert(*p != '\0');
            continue;
        }
        if (*p == '\r')
            continue;
        if (*p == '\n') {
            lines[n][len] = '\0';
            n++;
            len = 0;
            assert(n < max);
            continue;
        }
        assert(len < 127);
        lines[n][len++] = *p;
    }
    lines[n][len] = '\0';
    return n + 1;
}

static int find(char lines[][128], int n, const char *text)
{
    for (int i = 0; i < n; i++)
        if (strstr(lines[i], text) != NULL)
            return i;
    return -1;
}

static RaceView view(const char *sentence, Typed typed, const char *wrong)
{
    return (RaceView){
        .round = 3, .elapsed_ms = 74000, .sentence = sentence, .typed = typed,
        .wrong = wrong, .names = names, .gone = gone, .progress = progress, .self = 0
    };
}

static void check_fits(const RaceView *v, int width)
{
    static char frame[8192], lines[64][128];
    int row, col, rows, n;

    n = ui_race_frame(frame, sizeof frame, v, width, &row, &col, &rows);
    assert(n > 0 && n < (int)sizeof frame - 1 && frame[n] == '\0');
    n = visible(frame, lines, 64);
    for (int i = 0; i < n; i++)
        assert((int)strlen(lines[i]) <= width);
    assert(width < 80 || rows <= 24);   /* at 80 columns a default terminal shows it all */
    assert(row >= 1 && row <= rows && col >= 1 && col <= width);
}

/* Every line fits the width and the frame fits the 8192-byte buffer. Returns the lines. */
static int check_text(char *frame, int n, int width, char lines[][128])
{
    int count;

    assert(n > 0 && n < 8191 && frame[n] == '\0');
    count = visible(frame, lines, 64);
    for (int i = 0; i < count; i++)
        assert((int)strlen(lines[i]) <= width);
    return count;
}

static void check_other_screens(void)
{
    static char frame[8192], lines[64][128];
    static int ready[MAX_PLAYERS];
    Result results[MAX_PLAYERS];
    int rows, n, at;

    memset(names, 0, sizeof names);
    memset(gone, 0, sizeof gone);
    strcpy(names[0], "ana");
    strcpy(names[1], "ben");
    strcpy(names[2], "cy");
    ready[2] = 1;

    /* Lobby: three players, one ready. The rule is on row 5, as on the race screen. */
    LobbyView lobby = {.names = names, .ready = ready, .self = 0, .self_ready = 0,
                       .notice = "cy is ready"};
    n = check_text(frame, ui_lobby_frame(frame, sizeof frame, &lobby, 80, &rows), 80, lines);
    assert(strcmp(lines[0], "  Press Enter when you are ready. Ctrl-C or Ctrl-D quits.") == 0);
    assert(strcmp(lines[1], "  The race starts when everyone is ready.") == 0);
    assert(strcmp(lines[3], "  cy is ready") == 0);
    assert(lines[4][0] == '-' && strlen(lines[4]) == ROW_MAX);
    assert(strstr(lines[5], "Lobby") && strstr(lines[5], "1 of 3 ready"));
    assert(strlen(lines[5]) == ROW_MAX);                    /* right-aligned to the rule */
    at = find(lines, n, "ana");
    assert(at == 7 && lines[at][0] == '>' && strstr(lines[at], "waiting"));
    assert(strstr(lines[find(lines, n, "cy")], "ready"));
    assert(rows == 10);
    lobby.self_ready = 1;                                   /* after pressing Enter */
    ui_lobby_frame(frame, sizeof frame, &lobby, 80, &rows);
    visible(frame, lines, 64);
    assert(strcmp(lines[0], "  You are ready. The race starts when everyone is.") == 0);
    assert(strcmp(lines[1], "  Ctrl-C or Ctrl-D quits.") == 0);
    for (int width = 20; width <= 120; width += 20)
        check_text(frame, ui_lobby_frame(frame, sizeof frame, &lobby, width, &rows), width,
                   lines);

    /* Countdown: empty bars, the same rows as the race. */
    CountdownView count = {.names = names, .self = 0, .secs = 3};
    n = check_text(frame, ui_countdown_frame(frame, sizeof frame, &count, 80, &rows), 80,
                   lines);
    assert(strcmp(lines[2], "> _") == 0);
    assert(lines[4][0] == '-');
    assert(strstr(lines[5], "Get ready") && strstr(lines[5], "starts in 3"));
    assert(strstr(lines[find(lines, n, "ben")], "[....................]   0%   0 wpm"));
    assert(rows == 10);

    /* Results, with someone who did not finish and someone who left. */
    gone[2] = 1;
    results[0] = (Result){.id = 2, .wpm = 71, .took_ms = 10200};
    results[1] = (Result){.id = 0, .wpm = 62, .took_ms = 11400};
    results[2] = (Result){.id = 1, .wpm = 55, .took_ms = -1};
    ResultsView res = {.round = 1, .sentence = "Every handshake begins.", .names = names,
                       .gone = gone, .self = 0, .results = results, .count = 3, .secs = 6,
                       .top_rows = 4, .time_up = 1};
    n = check_text(frame, ui_results_frame(frame, sizeof frame, &res, 80, &rows), 80, lines);
    assert(strcmp(lines[0], "  Every handshake begins.") == 0);
    assert(strcmp(lines[2], "  You came 2nd of 3: 62 wpm in 11.4 s") == 0);
    assert(strcmp(lines[3], "  Time is up") == 0);
    assert(lines[4][0] == '-');                             /* rule on row 5, did not move */
    assert(strstr(lines[5], "Round 1 results") && strstr(lines[5], "lobby in 0:06"));
    assert(strcmp(lines[7], "  cy           1st  71 wpm  10.2 s") == 0);
    assert(strcmp(lines[8], "> ana          2nd  62 wpm  11.4 s") == 0);
    assert(strcmp(lines[9], "  ben          3rd  55 wpm  did not finish") == 0);
    gone[1] = 1;                                            /* a "-" from a player who left */
    ui_results_frame(frame, sizeof frame, &res, 80, &rows);
    visible(frame, lines, 64);
    assert(strstr(lines[9], "left"));
    gone[1] = 0;

    res.self = 2;                                           /* the winner */
    ui_results_frame(frame, sizeof frame, &res, 80, &rows);
    visible(frame, lines, 64);
    assert(strcmp(lines[2], "  You won! 71 wpm in 10.2 s") == 0);
    res.self = 1;
    ui_results_frame(frame, sizeof frame, &res, 80, &rows);
    visible(frame, lines, 64);
    assert(strcmp(lines[2], "  You did not finish: 3rd of 3, 55 wpm") == 0);

    res.top_rows = 7;                                       /* the race wrapped: rule moves */
    ui_results_frame(frame, sizeof frame, &res, 80, &rows);
    visible(frame, lines, 64);
    assert(lines[7][0] == '-');

    /* Eight 12-letter names at every width. */
    for (int id = 0; id < MAX_PLAYERS; id++) {
        snprintf(names[id], sizeof names[id], "player00000%c", '0' + id);
        ready[id] = id % 2;
        results[id] = (Result){.id = id, .wpm = 99999, .took_ms = id < 4 ? 98600 : -1};
    }
    res.count = MAX_PLAYERS;
    res.top_rows = 4;
    for (int width = 20; width <= 120; width += 20) {
        check_text(frame, ui_lobby_frame(frame, sizeof frame, &lobby, width, &rows), width, lines);
        check_text(frame, ui_countdown_frame(frame, sizeof frame, &count, width, &rows), width,
                   lines);
        check_text(frame, ui_results_frame(frame, sizeof frame, &res, width, &rows), width, lines);
    }
    ui_lobby_frame(frame, sizeof frame, &lobby, 80, &rows);
    assert(rows == 7 + MAX_PLAYERS);
    assert(strstr(frame, "player000007"));

    /* Names are validated, but a sentence from the network is not printed raw. */
    res.sentence = "bad \033[2J text";
    ui_results_frame(frame, sizeof frame, &res, 80, &rows);
    assert(strstr(frame, "\033[2J") == NULL);

    memset(names, 0, sizeof names);
    memset(progress, 0, sizeof progress);
}

int main(void)
{
    static char frame[8192], lines[64][128];
    char sentence[MAX_SENTENCE + 1];
    int row, col, rows, n, at;

    /* Two players, a short sentence, two mistakes. */
    strcpy(names[0], "ana");
    strcpy(names[1], "ben");
    progress[0] = (Progress){.correct = 5, .wpm = 62, .state = 'r'};
    progress[1] = (Progress){.correct = 10, .wpm = 55, .state = 'f'};
    RaceView v = view("Every handshake", (Typed){.correct = 6, .wrong = 2}, "xy");

    ui_race_frame(frame, sizeof frame, &v, 80, &row, &col, &rows);
    n = visible(frame, lines, 64);
    assert(strcmp(lines[0], "  Every handshake") == 0);
    assert(strcmp(lines[2], "> Every xy") == 0);
    assert(row == 3 && col == 11);      /* just after the last key */
    assert(find(lines, n, "! 2 mistakes: press Backspace") == 3);
    assert(find(lines, n, "Round 3") >= 0 && find(lines, n, "time 1:14") >= 0);
    at = find(lines, n, "ana");
    assert(at >= 0 && lines[at][0] == '>');                 /* ours, marked */
    assert(strstr(lines[at], "[########............]  40%  62 wpm"));  /* 6 of 15, ours */
    assert(strstr(lines[find(lines, n, "ben")], "DONE  55 wpm"));
    assert(strstr(frame, "\033[7;31mxy\033[0m"));           /* mistakes stand out */
    check_fits(&v, 80);

    /* Finished, and a player who left. */
    gone[1] = 1;
    v.typed = (Typed){.correct = 15};
    ui_race_frame(frame, sizeof frame, &v, 80, &row, &col, &rows);
    n = visible(frame, lines, 64);
    assert(find(lines, n, "Finished! Waiting for the others") == 3);
    assert(strstr(lines[find(lines, n, "ana")], "DONE"));
    assert(strstr(lines[find(lines, n, "ben")], "LEFT"));
    gone[1] = 0;

    /* Eight 12-letter names and a 200-character sentence. */
    memset(sentence, 0, sizeof sentence);
    for (int i = 0; i < MAX_SENTENCE; i++)
        sentence[i] = i % 7 == 6 ? ' ' : (char)('a' + i % 26);
    sentence[MAX_SENTENCE - 1] = '.';
    for (int id = 0; id < MAX_PLAYERS; id++) {
        snprintf(names[id], sizeof names[id], "player00000%c", '0' + id);
        progress[id] = (Progress){.correct = id * 25, .wpm = 99999,
                                           .state = id == 7 ? 'l' : 'r'};
    }
    v = view(sentence, (Typed){.correct = 150, .wrong = MAX_WRONG}, "zzzzzzzzzzzzzzzzzzzz");
    for (int width = 20; width <= 120; width += 20)
        check_fits(&v, width);

    ui_race_frame(frame, sizeof frame, &v, 80, &row, &col, &rows);
    n = visible(frame, lines, 64);
    for (int id = 0; id < MAX_PLAYERS; id++)
        assert(find(lines, n, names[id]) >= 0);
    assert(strstr(lines[find(lines, n, "player000007")], "LEFT"));
    assert(find(lines, n, "other keys are ignored") >= 0);

    /* Typing past the end of the sentence with mistakes still fits. */
    v.typed = (Typed){.correct = MAX_SENTENCE - 1, .wrong = MAX_WRONG};
    check_fits(&v, 80);
    check_fits(&v, 30);

    /* Nothing from the network is printed raw. */
    v = view("bad \033[2J text", (Typed){0}, "");
    ui_race_frame(frame, sizeof frame, &v, 80, &row, &col, &rows);
    assert(strstr(frame, "\033[2J") == NULL);

    check_other_screens();
    puts("test_ui: ok");
}
