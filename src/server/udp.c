#include "server/udp.h"

#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "common/net.h"

int udp_open(int port)
{
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons((unsigned short)port)
    };
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd < 0)
        return -1;
    if (bind(fd, (const struct sockaddr *)&addr, sizeof addr) < 0 ||
        set_nonblocking(fd) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int udp_send(int fd, const struct sockaddr_in *peer, const char *text)
{
    size_t len = strlen(text);
    ssize_t sent = sendto(fd, text, len, 0, (const struct sockaddr *)peer, sizeof *peer);

    return sent == (ssize_t)len ? 0 : -1;
}
