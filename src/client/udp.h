#ifndef CLIENT_UDP_H
#define CLIENT_UDP_H

#include <netinet/in.h>

#include "common/config.h"

/* Find an OFFER on the discovery port. The peer includes the offered TCP port. */
int udp_discover(int port, struct sockaddr_in *peer);

/* Open a nonblocking UDP socket for the server at the TCP peer's address and port. */
int udp_open(int tcp);

/* Like datagram_read(), but returns 0 for a datagram not from the server's port. */
int udp_read(int fd, char text[MAX_LINE + 1]);

/* HELLO to the server's address and port. */
void udp_hello(int fd, int id, unsigned long long token);

#endif
