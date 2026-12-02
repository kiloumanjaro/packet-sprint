#include "server/sentences.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/config.h"

static char sentences[MAX_SENTENCES][MAX_SENTENCE + 1];
static int count;
static int last;        /* index of the previous pick, -1 = none yet */

/* Byte by byte, because fgets() would hide a NUL and split a long line in two. */
static int read_lines(FILE *f, const char *path, char *err, size_t size)
{
    int len = 0, c;

    while ((c = getc(f)) != EOF) {
        int line = count + 1;

        if (count == MAX_SENTENCES) {
            snprintf(err, size, "%s line %d: more than %d sentences", path, line, MAX_SENTENCES);
            return -1;
        }
        if (c == '\n') {
            if (len == 0) {
                snprintf(err, size, "%s line %d: empty line", path, line);
                return -1;
            }
            sentences[count++][len] = '\0';
            len = 0;
            continue;
        }
        if (c < 32 || c > 126) {
            snprintf(err, size, "%s line %d: byte 0x%02x is not printable ASCII", path, line, c);
            return -1;
        }
        if (len == MAX_SENTENCE) {
            snprintf(err, size, "%s line %d: longer than %d characters", path, line, MAX_SENTENCE);
            return -1;
        }
        sentences[count][len++] = (char)c;
    }
    if (ferror(f)) {
        snprintf(err, size, "%s: %s", path, strerror(errno));
        return -1;
    }
    if (len > 0)                /* the last line has no newline */
        sentences[count++][len] = '\0';

    if (count == 0) {
        snprintf(err, size, "%s: the file is empty", path);
        return -1;
    }
    if (count < 2) {            /* with one, every race would repeat it */
        snprintf(err, size, "%s: only 1 sentence, at least 2 are needed", path);
        return -1;
    }
    return 0;
}

int sentences_load(const char *path, char *err, size_t size)
{
    FILE *f = fopen(path, "r");
    int result;

    count = 0;
    last = -1;
    if (f == NULL) {
        snprintf(err, size, "%s: %s", path, strerror(errno));
        return -1;
    }
    result = read_lines(f, path, err, size);
    fclose(f);
    return result;
}

const char *sentences_pick(void)
{
    int i;

    if (last < 0) {
        i = rand() % count;
    } else {
        i = rand() % (count - 1);
        if (i >= last)          /* step over the previous pick */
            i++;
    }
    last = i;
    return sentences[i];
}
