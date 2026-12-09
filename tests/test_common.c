#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "common/net.h"
#include "common/protocol.h"
#include "common/typing.h"

static void test_linebuf(void)
{
    LineBuf lb = {0};
    char line[MAX_LINE], big[MAX_LINE];
    int p[2];

    assert(pipe(p) == 0);
    assert(write(p[1], "PI", 2) == 2);                  /* half a message */
    assert(linebuf_read(&lb, p[0]) == 2 && linebuf_next(&lb, line) == 0);
    assert(write(p[1], "NG\nKEYS  a \nX", 13) == 13);   /* the rest, one more, and a bit */
    assert(linebuf_read(&lb, p[0]) == 13);
    assert(linebuf_next(&lb, line) == 1 && strcmp(line, "PING") == 0);
    assert(linebuf_next(&lb, line) == 1 && strcmp(line, "KEYS  a ") == 0);
    assert(linebuf_next(&lb, line) == 0 && lb.len == 1);

    memset(big, 'x', sizeof big);                       /* no newline ever arrives */
    assert(write(p[1], big, sizeof big) == MAX_LINE);
    assert(linebuf_read(&lb, p[0]) == MAX_LINE - 1 && linebuf_next(&lb, line) == -1);
    close(p[0]);
    close(p[1]);
}

static void test_protocol(void)
{
    assert(strcmp(proto_args("KEYS  a ", "KEYS"), " a ") == 0);
    assert(strcmp(proto_args("PING", "PING"), "") == 0);
    assert(proto_args("PINGX", "PING") == NULL);
    assert(name_valid("ana_1") && name_valid("abcdefghijkl"));
    assert(!name_valid("") && !name_valid("abcdefghijklm"));
    assert(!name_valid("a b") && !name_valid("\x1b[31m"));
}

static void test_typing(void)
{
    Typed t = {0, 0};

    typed_key(&t, "ab", KEY_BACKSPACE);                 /* nothing to delete */
    assert(t.correct == 0 && t.wrong == 0);
    typed_key(&t, "ab", 'a');
    typed_key(&t, "ab", 'x');
    typed_key(&t, "ab", 'b');                           /* right key, but after a mistake */
    assert(t.correct == 1 && t.wrong == 2);
    typed_key(&t, "ab", KEY_BACKSPACE);
    typed_key(&t, "ab", KEY_BACKSPACE);
    typed_key(&t, "ab", 'b');
    assert(typed_done(&t, "ab"));
    typed_key(&t, "ab", 'z');                           /* ignored after finishing */
    typed_key(&t, "ab", KEY_BACKSPACE);
    assert(typed_done(&t, "ab"));

    t.correct = t.wrong = 0;
    for (int i = 0; i < 100; i++)
        typed_key(&t, "ab", 'z');
    assert(t.wrong == MAX_WRONG);
}

static void test_standings(void)
{
    const char *bad[] = {
        "2 3 0:5:40:x", "2 3 0:5:40:rr", "2 3 0:5:40:r ", "2 3  0:5:40:r", "2 3 0:5::r",
        "2 3 8:5:40:r", "2 3 0:201:40:r", "2 3 0:5:1234567890:r", "2 3 0:5:40:r 0:6:40:r",
        "02 3 0:5:40:r", "2 03 0:5:40:r", "2 3 00:5:40:r", "2 3 -1:5:40:r", "2", "2 ", "",
    };
    Standings s = {0};

    assert(!standings_take(&s, "1 1 0:1:2:r"));         /* before any START */
    standings_start(&s, 2);
    assert(standings_take(&s, "2 1 0:5:40:r 1:0:0:f"));
    assert(s.seq == 1 && s.players[0].correct == 5 && s.players[0].wpm == 40);
    assert(s.players[1].state == 'f' && s.players[2].state == 0);
    assert(!standings_take(&s, "2 1 0:6:40:r"));        /* equal seq */
    assert(!standings_take(&s, "2 0 0:6:40:r"));        /* older seq */
    assert(!standings_take(&s, "1 9 0:6:40:r"));        /* another round */
    assert(!standings_take(&s, "3 9 0:6:40:r"));
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        assert(!standings_take(&s, bad[i]));
    assert(s.seq == 1 && s.players[0].correct == 5);    /* nothing bad got in */
    assert(standings_take(&s, "2 2 0:0:0:l"));          /* zeros are fine */
    assert(standings_take(&s, "2 3"));                  /* and so is nobody */
    assert(s.players[0].state == 0);

    s.racing = 0;                                       /* RESULTS */
    assert(!standings_take(&s, "2 9 0:6:40:r"));        /* late, though newer */
    standings_start(&s, 3);
    assert(standings_take(&s, "3 1 0:1:2:r") && s.seq == 1);   /* seq starts again */
}

int main(void)
{
    test_linebuf();
    test_protocol();
    test_typing();
    test_standings();
    printf("test_common: ok\n");
    return 0;
}
