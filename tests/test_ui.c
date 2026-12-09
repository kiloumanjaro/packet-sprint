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

    puts("test_ui: ok");
}
