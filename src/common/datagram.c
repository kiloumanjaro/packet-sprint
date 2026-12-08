#include "common/datagram.h"

#include <errno.h>
#include <stddef.h>
#include <sys/socket.h>

int datagram_read(int fd, char text[MAX_LINE + 1], struct sockaddr_in *peer)
{
    socklen_t peer_len = sizeof *peer;
    ssize_t n;

    do {
        n = recvfrom(fd, text, MAX_LINE + 1, 0, (struct sockaddr *)peer,
                     peer ? &peer_len : NULL);
    } while (n < 0 && errno == EINTR);
    if (n < 0)
        return -1;
    if (n == 0 || n > MAX_LINE)
        return 0;
    for (ssize_t i = 0; i < n; i++)
        if (text[i] < ' ' || text[i] > '~')
            return 0;
    text[n] = '\0';
    return 1;
}
