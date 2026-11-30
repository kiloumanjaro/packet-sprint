#ifndef NET_H
#define NET_H

#include "common/config.h"

/* TCP is a byte stream, so one read() may hold half a message or three of them.
   LineBuf collects bytes and hands back one whole line at a time. Start it zeroed. */
typedef struct {
    char buf[MAX_LINE];
    int len;
} LineBuf;

/* Reads whatever fits. >0 bytes read, 0 peer closed, -1 nothing right now, -2 error. */
int linebuf_read(LineBuf *lb, int fd);

/* 1 and a line in out (no newline), 0 no full line yet, -1 line too long. */
int linebuf_next(LineBuf *lb, char out[MAX_LINE]);

/* Milliseconds from a clock that never jumps. Use this for every timer. */
long long now_ms(void);

int set_nonblocking(int fd);

/* Turns off Nagle's algorithm so single keystrokes leave immediately. */
int set_nodelay(int fd);

#endif
