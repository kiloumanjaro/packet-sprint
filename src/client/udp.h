#ifndef CLIENT_UDP_H
#define CLIENT_UDP_H

#include <netinet/in.h>

/* Find an OFFER on the discovery port. The peer includes the offered TCP port. */
int udp_discover(int port, struct sockaddr_in *peer);

/* Open a nonblocking UDP socket to the same address and port as the TCP peer. */
int udp_connect(int tcp);

void udp_hello(int fd, int id, unsigned long long token);

#endif
