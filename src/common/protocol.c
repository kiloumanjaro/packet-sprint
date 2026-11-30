#include "common/protocol.h"

#include <string.h>

#include "common/config.h"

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
