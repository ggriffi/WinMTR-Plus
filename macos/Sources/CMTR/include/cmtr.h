// cmtr.h - small BSD-socket layer for WinMTR+ on macOS.
//
// All IPv4 addresses passed through this API are in network byte order.

#ifndef CMTR_H
#define CMTR_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    int      type;   // ICMP type: 0 echo reply, 11 time exceeded, 3 unreachable
    int      code;   // ICMP code
    uint32_t from;   // address that sent the reply
    uint16_t ident;  // identifier of the probe this reply answers
    uint16_t seq;    // sequence number of the probe this reply answers
} cmtr_reply;

// Opens an ICMP socket. Uses an unprivileged datagram socket (no root
// needed on macOS), falling back to a raw socket. Returns -1 on failure.
int  cmtr_icmp_open(void);
void cmtr_close(int fd);

// Sends one echo request with the given TTL. Returns 0 on success.
int  cmtr_icmp_send(int fd, uint32_t dst, int ttl, uint16_t ident, uint16_t seq, int payload);

// Waits up to timeout_ms for one packet. Returns 1 when out holds a reply
// to an echo request (direct reply, or an error quoting the request), 0 on
// timeout or an unrelated packet, -1 on a socket error (errno is set).
int  cmtr_icmp_recv(int fd, int timeout_ms, cmtr_reply *out);

// Forward lookup of an IPv4 address. Returns 0 on success.
int  cmtr_resolve(const char *host, uint32_t *addr);

// Reverse lookup (PTR). Returns 0 and the name on success.
int  cmtr_reverse(uint32_t addr, char *out, size_t len);

// First TXT record of a DNS name, all its strings joined. Returns 0 on success.
int  cmtr_txt(const char *name, char *out, size_t len);

// WHOIS (TCP port 43). Returns the number of bytes received, or -1.
long cmtr_whois(const char *server, const char *query, char *out, size_t len, int timeout_ms);

#endif
