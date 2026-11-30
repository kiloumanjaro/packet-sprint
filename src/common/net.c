#include "common/net.h"

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

int linebuf_read(LineBuf *lb, int fd)
{
    ssize_t n;

    if (lb->len == MAX_LINE)
        return -1;
    n = read(fd, lb->buf + lb->len, MAX_LINE - lb->len);
    if (n > 0) {
        lb->len += (int)n;
        return (int)n;
    }
    if (n == 0)
        return 0;
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        return -1;
    return -2;
}

int linebuf_next(LineBuf *lb, char out[MAX_LINE])
{
    char *nl = memchr(lb->buf, '\n', lb->len);
    int line_len;

    if (nl == NULL)
        return lb->len == MAX_LINE ? -1 : 0;

    line_len = (int)(nl - lb->buf);
    memcpy(out, lb->buf, line_len);
    out[line_len] = '\0';
    lb->len -= line_len + 1;
    memmove(lb->buf, nl + 1, lb->len);
    return 1;
}

long long now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags < 0)
        return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int set_nodelay(int fd)
{
    int on = 1;

    return setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
}
