#ifndef SERVER_UDP_H
#define SERVER_UDP_H

#include <netinet/in.h>

/* Opens a non-blocking UDP socket on port. Returns the fd or -1. */
int udp_open(int port);

/* 0 if the whole datagram was sent, -1 on error. */
int udp_send(int fd, const struct sockaddr_in *peer, const char *text);

#endif
