#undef NDEBUG
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "common/config.h"
#include "server/sentences.h"

#define TEST_FILE "build/test_sentences.txt"
#define PICKS     1000

/* The size of a literal without its last NUL, so it can hold NULs of its own. */
#define GOOD(text)              assert(load(text, sizeof text - 1) == 0)
#define BAD(text, where, why)   check_bad(text, sizeof text - 1, where, why)

static char err[256];

static int load(const char *data, size_t len)
{
    FILE *f = fopen(TEST_FILE, "wb");
    int result;

    assert(f != NULL);
    assert(fwrite(data, 1, len, f) == len);
    assert(fclose(f) == 0);
    err[0] = '\0';
    result = sentences_load(TEST_FILE, err, sizeof err);
    assert(remove(TEST_FILE) == 0);
    return result;
}

static void check_error(const char *where, const char *why)
{
    assert(strstr(err, where) != NULL);
    assert(strstr(err, why) != NULL);
    assert(strchr(err, '\n') == NULL);
}

static void check_bad(const char *data, size_t len, const char *where, const char *why)
{
    assert(load(data, len) == -1);
    check_error(where, why);
}

/* Picks only these, all of them, and never the same one twice in a row. */
static void check_picks(const char *want[], int n)
{
    int seen[MAX_SENTENCES] = {0};
    int previous = -1;

    for (int i = 0; i < PICKS; i++) {
        const char *s = sentences_pick();
        int at = 0;

        while (at < n && strcmp(s, want[at]) != 0)
            at++;
        assert(at < n);
        assert(at != previous);
        seen[at] = 1;
        previous = at;
    }
    for (int i = 0; i < n; i++)
        assert(seen[i]);
}

static void test_real_file(void)
{
    assert(sentences_load("data/sentences.txt", err, sizeof err) == 0);
    for (int i = 0; i < PICKS; i++) {
        size_t len = strlen(sentences_pick());

        assert(len >= 1 && len <= MAX_SENTENCE);
    }
}

static void test_good_file(void)
{
    const char *three[] = { "one fish", "two fish", "red fish" };
    const char *two[] = { "this one", "that one" };
    const char *edges[] = { " ~", "~ " };       /* bytes 32 and 126 */

    GOOD("one fish\ntwo fish\nred fish\n");
    check_picks(three, 3);
    GOOD("one fish\ntwo fish\nred fish");
    check_picks(three, 3);
    GOOD("this one\nthat one\n");
    check_picks(two, 2);
    GOOD(" ~\n~ \n");
    check_picks(edges, 2);
}

static void test_first_pick(void)
{
    int seen[3] = {0};

    for (int i = 0; i < PICKS; i++) {
        GOOD("a\nb\nc\n");
        seen[sentences_pick()[0] - 'a'] = 1;
    }
    assert(seen[0] && seen[1] && seen[2]);
}

static void test_length_limit(void)
{
    char data[MAX_SENTENCE * 3], longest[MAX_SENTENCE + 1];
    const char *want[] = { "short", longest };
    int len;

    memset(longest, 'x', MAX_SENTENCE);
    longest[MAX_SENTENCE] = '\0';

    len = snprintf(data, sizeof data, "short\n%s\n", longest);
    assert(load(data, len) == 0);
    check_picks(want, 2);
    len = snprintf(data, sizeof data, "short\n%s", longest);
    assert(load(data, len) == 0);
    check_picks(want, 2);

    len = snprintf(data, sizeof data, "short\n%sx\n", longest);
    check_bad(data, len, "line 2:", "longer than");
    len = snprintf(data, sizeof data, "short\n%sx", longest);
    check_bad(data, len, "line 2:", "longer than");
    len = snprintf(data, sizeof data, "short\n%s%s\n", longest, longest);
    check_bad(data, len, "line 2:", "longer than");
}

static void test_count_limit(void)
{
    static char lines[MAX_SENTENCES][16];
    const char *want[MAX_SENTENCES];
    char data[(MAX_SENTENCES + 1) * 16], where[16];
    int len = 0;

    for (int i = 0; i < MAX_SENTENCES; i++) {
        snprintf(lines[i], sizeof lines[i], "line %c%c", 'A' + i / 26, 'a' + i % 26);
        want[i] = lines[i];
        len += snprintf(data + len, sizeof data - len, "%s\n", lines[i]);
    }
    assert(load(data, len) == 0);
    check_picks(want, MAX_SENTENCES);
    assert(load(data, len - 1) == 0);           /* no final newline */
    check_picks(want, MAX_SENTENCES);

    snprintf(where, sizeof where, "line %d:", MAX_SENTENCES + 1);
    len += snprintf(data + len, sizeof data - len, "extra");
    check_bad(data, len, where, "more than");
    len += snprintf(data + len, sizeof data - len, "\n");
    check_bad(data, len, where, "more than");
}

static void test_bad_lines(void)
{
    BAD("one\n\nthree\n", "line 2:", "empty line");
    BAD("\none\ntwo\n", "line 1:", "empty line");
    BAD("one\ntwo\n\n", "line 3:", "empty line");
    BAD("\n", "line 1:", "empty line");

    BAD("one\r\ntwo\r\n", "line 1:", "0x0d");
    BAD("one\ntwo\nthree\r\n", "line 3:", "0x0d");
    BAD("one\ntw\to\n", "line 2:", "0x09");

    BAD("one\ntwo\0hidden\nthree\n", "line 2:", "0x00");
    BAD("one\n\0hidden\nthree\n", "line 2:", "0x00");
    BAD("one\ntwo\nthree\0", "line 3:", "0x00");

    BAD("one\ntwo\x1f\n", "line 2:", "0x1f");
    BAD("one\ntwo\nthree\x7f\n", "line 3:", "0x7f");
    BAD("one\ncaf\xc3\xa9\n", "line 2:", "0xc3");
    BAD("one\ntwo\xff\nthree\n", "line 2:", "0xff");    /* must not look like EOF */
}

static void test_too_few(void)
{
    BAD("", TEST_FILE, "empty");
    BAD("only one\n", TEST_FILE, "at least 2");
    BAD("only one", TEST_FILE, "at least 2");
}

static void test_unreadable(void)
{
    assert(sentences_load("build/no_such_file.txt", err, sizeof err) == -1);
    check_error("build/no_such_file.txt", strerror(ENOENT));
    assert(sentences_load("build", err, sizeof err) == -1);     /* a directory */
    check_error("build:", strerror(EISDIR));
}

static void test_load_after_failure(void)
{
    const char *want[] = { "new a", "new b" };

    BAD("an old sentence\nanother old sentence\na third\n\n", "line 4:", "empty line");
    GOOD("new a\nnew b\n");
    check_picks(want, 2);
}

int main(void)
{
    test_real_file();
    test_good_file();
    test_first_pick();
    test_length_limit();
    test_count_limit();
    test_bad_lines();
    test_too_few();
    test_unreadable();
    test_load_after_failure();
    printf("test_sentences: ok\n");
    return 0;
}
