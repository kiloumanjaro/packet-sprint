#include "client/ui.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define WRONG_ON    "\033[7;31m"    /* reverse video, so color is not the only sign */
#define ATTR_OFF    "\033[0m"
#define BOLD        "\033[1m"
#define EOL         "\033[K\r\n"    /* clear the rest of the old frame's line */

typedef struct {
    char *buf;
    int size, len;
} Out;

static int last_rows;           /* height of the frame on screen, 0 = none */

static void put(Out *o, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (o->len >= o->size - 1)
        return;
    va_start(ap, fmt);
    n = vsnprintf(o->buf + o->len, (size_t)(o->size - o->len), fmt, ap);
    va_end(ap);
    if (n > 0)
        o->len += n < o->size - o->len ? n : o->size - 1 - o->len;
}

static char safe(char c)
{
    return c >= ' ' && c <= '~' ? c : '?';
}

/* Where each line of the sentence starts when wrapped at width, breaking after a
   space when one fits. starts[n] is len. Returns n, the number of lines. */
static int wrap(const char *s, int len, int width, int starts[])
{
    int n = 0, start = 0;

    starts[n++] = 0;
    while (len - start > width) {
        int cut = start + width, b = cut;

        while (b > start && s[b - 1] != ' ')
            b--;
        starts[n++] = start = b > start ? b : cut;
    }
    starts[n] = len;
    return n;
}

static void player_row(Out *o, const RaceView *v, int id, int len, int width)
{
    const Progress *s = &v->progress[id];
    char bar[BAR + 1], state[16], text[ROW_MAX + 32];
    int correct = s->correct, filled, left;

    if (id == v->self)
        correct = v->typed.correct;     /* ours is known before the server says so */
    if (correct > len)
        correct = len;
    if (correct < 0)
        correct = 0;
    filled = len > 0 ? correct * BAR / len : 0;
    memset(bar, '#', (size_t)filled);
    memset(bar + filled, '.', (size_t)(BAR - filled));
    bar[BAR] = '\0';

    left = s->state == 'l' || v->gone[id];
    if (left)
        strcpy(state, "LEFT");
    else if (s->state == 'f' || (id == v->self && typed_done(&v->typed, v->sentence)))
        strcpy(state, "DONE");
    else
        snprintf(state, sizeof state, "%3d%%", len > 0 ? correct * 100 / len : 0);

    snprintf(text, sizeof text, "%c %-12s [%s] %s %3d wpm", id == v->self ? '>' : ' ',
             v->names[id][0] != '\0' ? v->names[id] : "?", bar, state, s->wpm);
    put(o, "%s%.*s%s" EOL, id == v->self ? BOLD : "", width, text,
        id == v->self ? ATTR_OFF : "");
}

int ui_race_frame(char *buf, int size, const RaceView *v, int width,
                  int *row, int *col, int *rows)
{
    Out o = {buf, size, 0};
    int starts[MAX_SENTENCE + 2];
    int len = (int)strlen(v->sentence), text_w, lines, line, c, r = 1, pad;
    int total = v->typed.correct + v->typed.wrong, rule = width < ROW_MAX ? width : ROW_MAX;
    long secs = (long)(v->elapsed_ms / 1000);
    char round[16], clock[32], head[ROW_MAX + 48], status[64];

    if (secs < 0)
        secs = 0;                       /* the clock never runs backwards on screen */

    if (size > 0)
        buf[0] = '\0';
    if (width > SCREEN_MAX)
        width = SCREEN_MAX;
    if (width < 8)
        width = 8;
    text_w = width - 2;                 /* "> " or "  " in front of every line */
    if (len > MAX_SENTENCE)
        len = MAX_SENTENCE;
    lines = wrap(v->sentence, len, text_w, starts);

    put(&o, "\033[H");
    for (line = 0; line < lines; line++, r++) {
        put(&o, "  ");
        for (int i = starts[line]; i < starts[line + 1]; i++)
            put(&o, "%c", safe(v->sentence[i]));
        put(&o, EOL);
    }
    put(&o, EOL);
    r++;

    /* The typing, broken where the sentence breaks so each line sits under its own. */
    put(&o, "> ");
    line = c = 0;
    for (int i = 0; i < total; i++) {
        int wrong = i >= v->typed.correct;
        int next = line + 1 < lines ? starts[line + 1] : len + MAX_WRONG + 1;

        if (i == next || c == text_w) {
            put(&o, "%s" EOL "  %s", wrong ? ATTR_OFF : "", wrong ? WRONG_ON : "");
            line++;
            r++;
            c = 0;
        }
        if (wrong && i == v->typed.correct)
            put(&o, WRONG_ON);
        put(&o, "%c", wrong ? safe(v->wrong[i - v->typed.correct]) : safe(v->sentence[i]));
        c++;
    }
    if (v->typed.wrong > 0)
        put(&o, ATTR_OFF);
    put(&o, EOL);
    *row = r;
    *col = 3 + c <= width ? 3 + c : width;
    r++;

    status[0] = '\0';
    if (v->typed.wrong > 0)
        snprintf(status, sizeof status, "! %d mistake%s: press Backspace%s", v->typed.wrong,
                 v->typed.wrong > 1 ? "s" : "",
                 v->typed.wrong >= MAX_WRONG ? ", other keys are ignored" : "");
    if (typed_done(&v->typed, v->sentence))
        put(&o, BOLD "%.*s" ATTR_OFF, width, "Finished! Waiting for the others");
    else
        put(&o, "%.*s", width, status);
    put(&o, EOL);
    r++;

    for (int i = 0; i < rule; i++)
        put(&o, "-");
    put(&o, EOL);
    r++;
    snprintf(round, sizeof round, "Round %d", v->round);
    snprintf(clock, sizeof clock, "time %ld:%02ld", secs / 60, secs % 60);
    pad = rule - (int)strlen(round) - (int)strlen(clock);
    snprintf(head, sizeof head, "%s%*s%s", round, pad > 1 ? pad : 1, "", clock);
    put(&o, "%.*s" EOL, width, head);   /* time right-aligned to the rule */
    r++;
    put(&o, EOL);
    r++;

    for (int id = 0; id < MAX_PLAYERS; id++) {
        if (v->names[id][0] == '\0' && v->progress[id].state == 0)
            continue;
        player_row(&o, v, id, len, width);
        r++;
    }
    put(&o, "\033[J\033[%d;%dH", *row, *col);
    *rows = r - 1;
    return o.len;
}

int ui_enabled(void)
{
    return isatty(STDOUT_FILENO);
}

static int screen_width(void)
{
    struct winsize ws;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0)
        return ws.ws_col;
    return SCREEN_MAX;
}

void ui_clear(void)
{
    fputs("\033[2J\033[H", stdout);
    fflush(stdout);
    last_rows = 0;
}

void ui_race(const RaceView *v)
{
    static char frame[FRAME_MAX];
    int row, col, rows, n = ui_race_frame(frame, sizeof frame, v, screen_width(),
                                          &row, &col, &rows);

    fwrite(frame, 1, (size_t)n, stdout);
    fflush(stdout);
    last_rows = rows;
}

void ui_race_end(void)
{
    if (last_rows > 0)
        printf("\033[%d;1H\r\n", last_rows);
    fflush(stdout);
    last_rows = 0;
}
