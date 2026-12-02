#ifndef SENTENCES_H
#define SENTENCES_H

#include <stddef.h>

/* Replaces whatever was loaded before. 0, or -1 with a one-line reason in err. */
int sentences_load(const char *path, char *err, size_t size);

/* A random sentence, never the same one twice in a row. Only after a successful load. */
const char *sentences_pick(void);

#endif
