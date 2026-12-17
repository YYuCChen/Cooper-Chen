#include <sys/socket.h>
#include <sys/un.h>
#include <stdint.h>
#ifndef CC_SOCKET
#define CC_SOCKET "/run/cooper-chen.sock"
#endif
/* one request in flight, byte order big endian. CC, version, operation, sequential token */
enum { REQUEST = 16, RESPONSE = 148, REVALIDATE_SCAN = 4, SCAN_UNCERTAIN = 6 };
static unsigned get32(const unsigned char *p) {
    return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
static void put32(unsigned char *p, unsigned x) {
    for (int i = 3; i >= 0; --i) {
        p[i] = x;
        x >>= 8;
    }
}
#ifndef __cplusplus
static int live(void);
#endif
