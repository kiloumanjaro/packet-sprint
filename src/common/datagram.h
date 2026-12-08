#ifndef DATAGRAM_H
#define DATAGRAM_H

#include <netinet/in.h>

#include "common/config.h"

/* 1 for a complete printable message, 0 for a discarded datagram, -1 if none
   can be read now. The socket must be nonblocking. Pass NULL if connected. */
int datagram_read(int fd, char text[MAX_LINE + 1], struct sockaddr_in *peer);

#endif
