// cmtr.c - small BSD-socket layer for WinMTR+ on macOS.

#include "cmtr.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <resolv.h>
#include <netdb.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>

#define DNS_CLASS_IN 1
#define DNS_TYPE_TXT 16

// ---------------------------------------------------------------------------
// ICMP
// ---------------------------------------------------------------------------

static uint16_t checksum(const uint8_t *p, size_t len)
{
    uint32_t sum = 0;
    while (len > 1) {
        sum += (uint32_t)((p[0] << 8) | p[1]);
        p += 2;
        len -= 2;
    }
    if (len)
        sum += (uint32_t)(p[0] << 8);
    while (sum >> 16)
        sum = (sum & 0xffff) + (sum >> 16);
    return (uint16_t)~sum;
}

int cmtr_icmp_open(void)
{
    // macOS allows ICMP datagram sockets without root; that is what ping uses.
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP);
    if (fd < 0)
        fd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (fd < 0)
        return -1;
    int rcv = 256 * 1024;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcv, sizeof(rcv));
    return fd;
}

void cmtr_close(int fd)
{
    if (fd >= 0)
        close(fd);
}

int cmtr_icmp_send(int fd, uint32_t dst, int ttl, uint16_t ident, uint16_t seq, int payload)
{
    uint8_t pkt[8 + 8192];
    if (payload < 0) payload = 0;
    if (payload > 8192) payload = 8192;
    size_t len = 8 + (size_t)payload;

    memset(pkt, 0, len);
    pkt[0] = 8;                         // echo request
    pkt[1] = 0;
    pkt[4] = (uint8_t)(ident >> 8);
    pkt[5] = (uint8_t)(ident & 0xff);
    pkt[6] = (uint8_t)(seq >> 8);
    pkt[7] = (uint8_t)(seq & 0xff);
    for (int i = 0; i < payload; i++)
        pkt[8 + i] = (uint8_t)(0x20 + i % 64);
    uint16_t ck = checksum(pkt, len);
    pkt[2] = (uint8_t)(ck >> 8);
    pkt[3] = (uint8_t)(ck & 0xff);

    if (setsockopt(fd, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl)) < 0)
        return -1;

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_len = sizeof(sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = dst;
    return sendto(fd, pkt, len, 0, (struct sockaddr *)&sa, sizeof(sa)) < 0 ? -1 : 0;
}

int cmtr_icmp_recv(int fd, int timeout_ms, cmtr_reply *out)
{
    struct pollfd pfd = { fd, POLLIN, 0 };
    int r = poll(&pfd, 1, timeout_ms);
    if (r < 0)
        return errno == EINTR ? 0 : -1;
    if (r == 0)
        return 0;

    uint8_t buf[2048];
    struct sockaddr_in from;
    socklen_t fromlen = sizeof(from);
    ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fromlen);
    if (n < 0)
        return (errno == EAGAIN || errno == EINTR) ? 0 : -1;

    const uint8_t *p = buf;
    size_t len = (size_t)n;

    // macOS hands ICMP sockets the whole IPv4 packet: skip the IP header.
    if (len >= 20 && (p[0] >> 4) == 4) {
        size_t ihl = (size_t)(p[0] & 0x0f) * 4;
        if (ihl < 20 || ihl > len)
            return 0;
        p += ihl;
        len -= ihl;
    }
    if (len < 8)
        return 0;

    out->type = p[0];
    out->code = p[1];
    out->from = from.sin_addr.s_addr;

    if (p[0] == 0) {                            // echo reply
        out->ident = (uint16_t)((p[4] << 8) | p[5]);
        out->seq   = (uint16_t)((p[6] << 8) | p[7]);
        return 1;
    }
    if (p[0] == 11 || p[0] == 3) {              // time exceeded / unreachable
        // quotes the original IP header plus the first 8 bytes of our request
        const uint8_t *in = p + 8;
        size_t inlen = len - 8;
        if (inlen < 20 || (in[0] >> 4) != 4)
            return 0;
        size_t ihl = (size_t)(in[0] & 0x0f) * 4;
        if (ihl < 20 || inlen < ihl + 8 || in[9] != IPPROTO_ICMP)
            return 0;
        const uint8_t *req = in + ihl;
        if (req[0] != 8)
            return 0;
        out->ident = (uint16_t)((req[4] << 8) | req[5]);
        out->seq   = (uint16_t)((req[6] << 8) | req[7]);
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Name lookups
// ---------------------------------------------------------------------------

int cmtr_resolve(const char *host, uint32_t *addr)
{
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || res == NULL)
        return -1;
    *addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr.s_addr;
    freeaddrinfo(res);
    return 0;
}

int cmtr_reverse(uint32_t addr, char *out, size_t len)
{
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_len = sizeof(sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = addr;
    return getnameinfo((struct sockaddr *)&sa, sizeof(sa), out, (socklen_t)len, NULL, 0, NI_NAMEREQD) == 0 ? 0 : -1;
}

static const unsigned char *skip_name(const unsigned char *p, const unsigned char *end)
{
    while (p < end) {
        unsigned l = *p;
        if (l == 0)
            return p + 1;
        if ((l & 0xC0) == 0xC0)
            return p + 2 <= end ? p + 2 : NULL;
        p += l + 1;
    }
    return NULL;
}

int cmtr_txt(const char *name, char *out, size_t len)
{
    if (len == 0)
        return -1;
    out[0] = '\0';

    unsigned char ans[4096];
    struct __res_state st;
    memset(&st, 0, sizeof(st));
    if (res_ninit(&st) != 0)
        return -1;
    int n = res_nquery(&st, name, DNS_CLASS_IN, DNS_TYPE_TXT, ans, sizeof(ans));
    res_ndestroy(&st);
    if (n < 12)
        return -1;
    if (n > (int)sizeof(ans))
        n = (int)sizeof(ans);

    const unsigned char *p = ans, *end = ans + n;
    int qd = (p[4] << 8) | p[5];
    int an = (p[6] << 8) | p[7];
    p += 12;
    for (int i = 0; i < qd; i++) {
        p = skip_name(p, end);
        if (!p || p + 4 > end)
            return -1;
        p += 4;
    }
    for (int i = 0; i < an; i++) {
        p = skip_name(p, end);
        if (!p || p + 10 > end)
            return -1;
        int type = (p[0] << 8) | p[1];
        int rdlen = (p[8] << 8) | p[9];
        p += 10;
        if (p + rdlen > end)
            return -1;
        if (type == DNS_TYPE_TXT && rdlen > 0) {
            size_t o = 0;
            const unsigned char *q = p, *qe = p + rdlen;
            while (q < qe) {
                int l = *q++;
                if (q + l > qe)
                    break;
                for (int k = 0; k < l && o + 1 < len; k++)
                    out[o++] = (char)q[k];
                q += l;
            }
            out[o] = '\0';
            return 0;
        }
        p += rdlen;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// WHOIS
// ---------------------------------------------------------------------------

static int connect_timeout(int fd, const struct sockaddr *sa, socklen_t salen, int timeout_ms)
{
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    int r = connect(fd, sa, salen);
    if (r < 0 && errno == EINPROGRESS) {
        struct pollfd pfd = { fd, POLLOUT, 0 };
        r = poll(&pfd, 1, timeout_ms);
        if (r == 1) {
            int err = 0;
            socklen_t el = sizeof(err);
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
            r = err == 0 ? 0 : -1;
        } else {
            r = -1;
        }
    }
    fcntl(fd, F_SETFL, flags);
    return r;
}

long cmtr_whois(const char *server, const char *query, char *out, size_t len, int timeout_ms)
{
    if (len == 0)
        return -1;
    out[0] = '\0';

    struct addrinfo hints, *res = NULL, *ai;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(server, "43", &hints, &res) != 0 || res == NULL)
        return -1;

    int fd = -1;
    for (ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0)
            continue;
        struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
        if (connect_timeout(fd, ai->ai_addr, ai->ai_addrlen, timeout_ms) == 0)
            break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0)
        return -1;

    char req[512];
    snprintf(req, sizeof(req), "%s\r\n", query);
    if (send(fd, req, strlen(req), 0) < 0) {
        close(fd);
        return -1;
    }

    size_t o = 0;
    ssize_t n;
    while (o + 1 < len && (n = recv(fd, out + o, len - 1 - o, 0)) > 0)
        o += (size_t)n;
    out[o] = '\0';
    close(fd);
    return (long)o;
}
