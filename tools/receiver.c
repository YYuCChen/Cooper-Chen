#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <string.h>
#include <signal.h>
#ifndef CC_TRACE
#define CC_TRACE "/run/cc7"
#endif
static unsigned ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned)t.tv_sec * 1000u + t.tv_nsec / 1000000;
}
int main(int argc, char **argv) {
    if (argc != 4 || strcmp(argv[1], "CC7"))
        return 2;
    unsigned lease[] = {7001, strtoul(argv[2], 0, 10), strtoul(argv[3], 0, 10), 0};
    if (!lease[1] || !lease[2] || lease[2] > 31)
        return 2;
    umask(0077);
    signal(SIGPIPE, SIG_IGN);
    int lock = open(CC_TRACE ".lock", O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB))
        return 3;
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = CC_TRACE ".sock"};
    int s = socket(AF_UNIX, SOCK_DGRAM, 0);
    unlink(a.sun_path);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a))
        return 4;
    int f = open(CC_TRACE ".lease", O_CREAT | O_WRONLY | O_TRUNC | O_NOFOLLOW, 0600);
    if (f < 0) {
        unlink(a.sun_path);
        return 4;
    }
    int status = 5;
#ifdef __linux__
    struct stat st;
    if (lstat("/var/local/data/CooperChen", &st) || !S_ISDIR(st.st_mode) ||
        chown(a.sun_path, st.st_uid, st.st_gid) || fchown(f, st.st_uid, st.st_gid))
        goto cleanup;
#endif
    unsigned start = ms(), last = start;
    status = 6;
    unsigned closing=0;
    if (fcntl(1, F_SETFL, O_NONBLOCK) < 0 || write(1, "CC7\n", 4) != 4)
        goto cleanup;
    while (ms() - start < 7200000 && ms() - last < 5000) {
        if(closing && ms()-closing>=1800){status=0;break;}
        struct pollfd p[] = {{0, POLLIN, 0}, {s, POLLIN, 0}};
        if (poll(p, 2, 500) < 0)
            break;
        if (p[0].revents) {
            char c;
            if (read(0, &c, 1) != 1)
                break;
            if (c == 'X') {
                lease[2]=0;
                lease[3]=closing=ms();
                if(pwrite(f,lease,sizeof lease,0)!=sizeof lease)break;
                continue;
            }
            if (c != 'H')
                break;
            lease[3] = last = ms();
            if (pwrite(f, lease, sizeof lease, 0) != sizeof lease)
                break;
        }
        if (p[1].revents) {
            char data[513];
            if (recv(s, data, sizeof data, 0) != 512)
                continue;
            if (write(1, data, 512) != 512)
                break;
        }
    }
cleanup:
    unlink(CC_TRACE ".lease");
    unlink(a.sun_path);
    return status;
}
