#ifndef SERVER_UDP_H
#define SERVER_UDP_H

/* TODO(M4): discovery replies, HELLO binding and STANDINGS datagrams.
   See docs/PROTOCOL.md, "UDP messages". */

/* Opens a non-blocking UDP socket on port. Returns the fd or -1. */
int udp_open(int port);

#endif
