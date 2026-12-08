#include "common/protocol.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "common/config.h"

int proto_uint(const char **text)
{
    const char *p = *text;
    int value = 0;

    if (*p < '0' || *p > '9')
        return -1;
    do {
        int digit = *p++ - '0';

        if (value > (INT_MAX - digit) / 10)
            return -1;
        value = value * 10 + digit;
    } while (*p >= '0' && *p <= '9');
    *text = p;
    return value;
}

int proto_token(const char *text, unsigned long long *token)
{
    if (strspn(text, "0123456789abcdefABCDEF") != 16 || text[16] != '\0')
        return -1;
    *token = strtoull(text, NULL, 16);
    return 0;
}

const char *proto_args(const char *line, const char *verb)
{
    size_t n = strlen(verb);

    if (strncmp(line, verb, n) != 0)
        return NULL;
    if (line[n] == '\0')
        return line + n;
    if (line[n] == ' ')
        return line + n + 1;
    return NULL;
}

int name_valid(const char *name)
{
    size_t n = strspn(name, "abcdefghijklmnopqrstuvwxyz"
                            "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");

    return n >= 1 && n <= MAX_NAME && name[n] == '\0';
}
