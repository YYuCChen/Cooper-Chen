#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "wire.h"
#include "stats_proto.h"

#ifndef STATS_NO_VMOST
#include "vmost_api.h"
#endif

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int client;
static volatile sig_atomic_t g_running = 1;

static void on_sig(int sig) {
    (void)sig;
    g_running = 0;
}

static void worker_sleep_ms(void *ctx, unsigned ms) {
    (void)ctx;
    while (g_running && poll(NULL, 0, (int)ms) < 0 && errno == EINTR) {
    }
}

/* ---------- Live MOST 0x06/0xF0 Transport ---------- */
typedef struct {
    int connected;
    int shadow_ok;
    int awaiting, cancelled;
    int fd;
    uint8_t want_ecu;
    const uint8_t *want;
    size_t want_len;
    uint8_t got[4096];
    int got_len; /* >0 reply, -2 NRC, -4 busy, 0 none */
    uint8_t got_nrc;
} MostWorkerCtx;

// No request ID below IPC. Never reuse an unresolved manual request.
// A timed-out live gauge cools down and drops its first matching reply.
static uint64_t drained_at;
static uint32_t unresolved;
static const int keys[] = {4, 0x4205, 0x586f, 0x42, 0x1f, 15, 6, 7, 0x3c, 16, 0x5889, 3, 0x4201, 0x442c, 0xda2e, 0x40c1};
static int ambiguous_negative(uint8_t ecu, uint8_t service) {
    if (!unresolved) return 0;
    int i = stats_ecu_index_by_addr(ecu);
    if (i < 0 || i >= 6) return 1;
    if (service == 0x19) return !!(unresolved & (1u << (17 + 2*i)));
    if (service == 0x22 && (unresolved & (1u << (16 + 2*i)))) return 1;
    if(service==34 && ((i==4 && (unresolved&0x70000000u)) || (!i && (unresolved>>31))))return 1;
    if (i <= 1)
        for (int j = i ? 14 : 0; j < (i ? 16 : 14); ++j)
            if ((unresolved & (1u << j)) && (keys[j] > 255 ? 0x22 : 1) == service) return 1;
    return 0;
}
#ifndef STATS_NO_VMOST
static void most_on_msg(const VMost_Msg_t *msg, void *user_data) {
    MostWorkerCtx *ctx = (MostWorkerCtx *)user_data;
    const uint8_t *inner = NULL;
    size_t inner_len = 0;
    uint8_t ecu_rx = 0;
    uint8_t nrc = 0;
    int pr;
    size_t echo;

    if (!ctx || !msg || !ctx->want || ctx->got_len != 0 || msg->fblock_id != STATS_MOST_FBLOCK ||
        msg->func_id != STATS_MOST_FKT || !msg->data || msg->data_len == 0) {
        return;
    }
    pr = stats_most_parse(msg->data, msg->data_len, &ecu_rx, &inner, &inner_len, &nrc);
    if (pr == STATS_ERR_NRC) {
        if (unresolved || nrc == 0x78u)
            return;
        ctx->got_nrc = nrc;
        ctx->got_len = (nrc == 0x21u) ? STATS_ERR_BUSY : STATS_ERR_NRC;
        return;
    }
    if (pr != 1 || inner_len < 1u) {
        // A matching truncated tunnel envelope is a bad read, not an offline module.
        const uint8_t *d = msg->data;
        if (msg->data_len >= 7 && d[2] == 0x71 && d[3] == 1 && d[4] == (STATS_MOST_ROUTINE_DIAG >> 8) &&
            d[5] == (STATS_MOST_ROUTINE_DIAG & 255) && d[6] == ctx->want_ecu)
            ctx->got_len = STATS_ERR_FORMAT;
        return;
    }
    if (ecu_rx != ctx->want_ecu) {
        return;
    }
    if (inner_len >= 3u && inner[0] == 0x7Fu && inner[1] == ctx->want[0]) {
        if (ambiguous_negative(ecu_rx, inner[1]) || inner[2] == 0x78u)
            return;
        ctx->got_nrc = inner[2];
        ctx->got_len = (inner[2] == 0x21u) ? STATS_ERR_BUSY : STATS_ERR_NRC;
        return;
    }
    if (ctx->want[0] == 0x19u) {
        echo = 1u;
    } else {
        echo = ctx->want_len - 1u;
    }
    if (ctx->want[0] == 0x19 && inner[0] == 0x59 &&
        (inner_len < 3 || inner[1] != 2 || (inner_len - 3) % 4)) {
        ctx->got_len = STATS_ERR_FORMAT;
        return;
    }
    if (inner[0] != (uint8_t)(ctx->want[0] + 0x40u) || inner_len < 1u + echo ||
        (echo > 0u && memcmp(inner + 1, ctx->want + 1, echo) != 0) || inner_len > sizeof(ctx->got)) {
        return;
    }
    memcpy(ctx->got, inner, inner_len);
    ctx->got_len = (int)inner_len;
}

static int most_open_ctx(MostWorkerCtx *ctx) {
    int rc;
    if (ctx->shadow_ok)
        return 1;
    memset(ctx, 0, sizeof(*ctx));
    ctx->fd = -1;

    rc = vmostConnect(most_on_msg, ctx, 0);
    if (rc != 0) {
        fprintf(stderr, "[cooper-worker] vmostConnect failed: %d (%s)\n", rc, vmostErrToString(rc));
        return 0;
    }
    ctx->connected = 1;
    if (vmostFileDescriptorGet(&ctx->fd) != 0 || ctx->fd < 0) {
        vmostDisconnect();
        ctx->connected = 0;
        return 0;
    }
    rc = vmostFblockShadowRegister((uint8_t)STATS_MOST_FBLOCK, (uint8_t)STATS_MOST_INST);
    if (rc != 0) {
        fprintf(stderr, "[cooper-worker] shadowRegister(06.F0) failed: %d (%s)\n", rc,
                vmostErrToString(rc));
        vmostDisconnect();
        ctx->connected = 0;
        ctx->fd = -1;
        return 0;
    }
    ctx->shadow_ok = 1;
    return 1;
}

static void most_close_ctx(MostWorkerCtx *ctx) {
    if (!ctx)
        return;
    if (ctx->shadow_ok) {
        vmostFblockShadowDeregister((uint8_t)STATS_MOST_FBLOCK, (uint8_t)STATS_MOST_INST);
        ctx->shadow_ok = 0;
    }
    if (ctx->connected) {
        vmostDisconnect();
        ctx->connected = 0;
    }
    ctx->fd = -1;
}

static int most_transport_exchange(void *vctx, uint8_t ecu, const uint8_t *req, size_t req_len,
                                   int allow_clear_flow, uint8_t *reply, size_t reply_cap,
                                   unsigned timeout_ms, uint8_t *nrc_out, unsigned *elapsed_ms_out) {
    MostWorkerCtx *ctx = (MostWorkerCtx *)vctx;
    uint8_t frame[64];
    size_t flen;
    VMost_Msg_t msg;
    uint64_t t0 = stats_mono_ms();
    uint64_t end;
    uint64_t resend_at = 0;
    unsigned retries = 0;

    if (nrc_out)
        *nrc_out = 0;
    if (elapsed_ms_out)
        *elapsed_ms_out = 0;
    if (!ctx || !ctx->shadow_ok)
        return STATS_ERR_LINK;

    flen = stats_most_frame(ecu, req, req_len, allow_clear_flow, frame, sizeof(frame));
    if (flen == 0) {
        return STATS_ERR_LINK;
    }

    ctx->want_ecu = ecu;
    ctx->want = req;
    ctx->want_len = req_len;
    ctx->got_len = 0;
    ctx->got_nrc = 0;

    memset(&msg, 0, sizeof(msg));
    msg.dev_addr = 0xFFFFu;
    msg.fblock_id = (uint8_t)STATS_MOST_FBLOCK;
    msg.inst_id = (uint8_t)STATS_MOST_INST;
    msg.func_id = (uint16_t)STATS_MOST_FKT;
    msg.op_type = STATS_MOST_OP_START;
    msg.data_len = (uint16_t)flen;
    msg.data = frame;
    msg.reserved_14 = 0;

    end = t0 + (timeout_ms ? timeout_ms : 2000u);
    if (!live() || vmostMostMsgSend(&msg) != 0) {
        ctx->want = NULL;
        return STATS_ERR_LINK;
    }

    ctx->awaiting = 1;
    while ((ctx->got_len == 0 || ctx->got_len == STATS_ERR_BUSY) && g_running) {
        uint64_t now = stats_mono_ms();
        uint64_t until;
        struct pollfd pfd[2];
        if (now >= end)
            break;

        if (ctx->got_len == STATS_ERR_BUSY) {
            ctx->awaiting = 0;
            if (resend_at == 0) {
                if (retries == 3)
                    break;
                resend_at = now + (120u << retries++);
            }
        }
        if (resend_at != 0 && now >= resend_at) {
            resend_at = 0;
            ctx->got_len = 0;
            if (!live() || vmostMostMsgSend(&msg) != 0) {
                ctx->want = NULL;
                return STATS_ERR_LINK;
            }
            ctx->awaiting = 1;
            continue;
        }
        until = (resend_at != 0 && resend_at < end) ? resend_at : end;
        pfd[0] = (struct pollfd){ctx->fd, POLLIN, 0};
        pfd[1] = (struct pollfd){client, POLLIN, 0};
        int ready = poll(pfd, ctx->cancelled ? 1 : 2, (int)(until - now));
        if (ready < 0 && errno != EINTR) {
            ctx->want = NULL;
            return STATS_ERR_LINK;
        }
        if (ready > 0) {
            if ((pfd[0].revents & (POLLHUP | POLLERR | POLLNVAL)) ||
                ((pfd[0].revents & POLLIN) && vmostProcessMessages() < 0)) {
                ctx->want = NULL;
                return STATS_ERR_LINK;
            }
            if (!ctx->cancelled && pfd[1].revents) {
                // Leave the original deadline intact. Only receive the
                // outstanding reply, with no resends or publication.
                ctx->cancelled = 1;
            }
            if (ctx->cancelled && ctx->got_len) break;
        }
    }

    ctx->want = NULL;
    if (ctx->got_len > 0 || ctx->got_len == STATS_ERR_BUSY || ctx->got_len == STATS_ERR_NRC)
        ctx->awaiting = 0;
    if (ctx->cancelled) return STATS_ERR_LINK;
    if (elapsed_ms_out) {
        uint64_t dt = stats_mono_ms() - t0;
        *elapsed_ms_out = (unsigned)dt;
    }
    if (ctx->got_len == STATS_ERR_BUSY) {
        if (nrc_out)
            *nrc_out = 0x21u;
        return STATS_ERR_BUSY;
    }
    if (ctx->got_len == STATS_ERR_NRC) {
        if (nrc_out)
            *nrc_out = ctx->got_nrc;
        return STATS_ERR_NRC;
    }
    if (ctx->got_len == STATS_ERR_FORMAT)
        return STATS_ERR_FORMAT;
    if (ctx->got_len <= 0) {
        return STATS_ERR_TIMEOUT;
    }
    if ((size_t)ctx->got_len > reply_cap) {
        return STATS_ERR_LINK;
    }
    memcpy(reply, ctx->got, (size_t)ctx->got_len);
    return ctx->got_len;
}
#endif

#include <sys/stat.h>
#include <sys/time.h>
static MostWorkerCtx bus;
static int live(void) {
    struct pollfd p = {client, POLLIN, 0};
    return g_running && poll(&p, 1, 0) == 0;
}
// A transport failure invalidates this client. Module failures stay local.
static int link_failed;
static uint64_t reopen_at;
static unsigned failures;
static uint64_t quiet[32];
static int ask(int idx, int key, uint8_t *out, int cap, uint8_t *nrc) {
    const StatsEcuMeta *e = stats_ecu_meta(idx);
    int scan = key == 0x1902;
    uint8_t q[] = {scan        ? 0x19
                   : key > 255 ? 0x22
                               : 1,
                   scan        ? 2
                   : key > 255 ? key >> 8
                               : key,
                   scan ? 0xaf : key};
    int slot = 16 + idx * 2 + scan;
    if(idx==4 && key==0x4205)slot=28;
    else if(idx==4 && key==0xd10d)slot=29;
    else if(idx==4 && key==0xd114)slot=30;
    else if(idx==0 && key==0x48c8)slot=31;
    else if (!scan && key != 0xf186) {
        for (slot = 0; slot < 16 && keys[slot] != key; ++slot) {
        }
        if (slot == 16)
            return STATS_ERR_FORMAT;
    }
    unsigned wait = scan ? e->dtc_timeout_ms : key == 0xf186 ? 2200 : 1800;
    if(key==4 || (idx==0 && (key==0x4201 || key==0x4205)))wait=350;
    uint64_t now = stats_mono_ms();
    if (link_failed || !live())
        return STATS_ERR_LINK;
    if (now < reopen_at) {
        link_failed = 1;
        return STATS_ERR_LINK;
    }
    uint32_t bit = 1u << slot;
    if (slot >= 16 && slot<28 && (unresolved & bit))
        return STATS_ERR_UNCERTAIN;
    if (now < quiet[slot])
        return STATS_ERR_TIMEOUT;
    bus.awaiting = bus.cancelled = 0;
    int r = most_open_ctx(&bus) && live()
                ? most_transport_exchange(&bus, e->addr, q, key > 255 ? 3 : 2, 0, out, cap, wait, nrc, NULL)
                : STATS_ERR_LINK;
    if (r == STATS_ERR_LINK || r == STATS_ERR_TIMEOUT || r == STATS_ERR_FORMAT) {
        if (bus.awaiting) {
            if (!(unresolved & bit))
                fprintf(stderr, "[cooper-worker] unresolved item %d\n", slot);
            unresolved |= bit;
            if (slot < 16 || slot>=28)
                quiet[slot] = stats_mono_ms() + (wait<1800 ? 1800 : wait);
        } else if (!bus.cancelled && live()) {
            quiet[slot] = stats_mono_ms() + (wait<1800 ? 1800 : wait);
        }
        most_close_ctx(&bus);
        if (r == STATS_ERR_LINK) {
            link_failed = 1;
            // The client explicitly left. Do not penalize the next
            // client with the transport-failure backoff.
            if (bus.cancelled)
                drained_at = stats_mono_ms();
            else if (live()) {
                reopen_at = stats_mono_ms() + (250u << failures);
                if (failures < 4)
                    ++failures;
            }
        }
    } else {
        failures = 0;
        if (r > 0 && (unresolved & bit)) {
            // A gauge sample may be late. Wait for the next normal poll.
            unresolved &= ~bit;
            return STATS_ERR_UNCERTAIN;
        }
    }
    return r;
}
static unsigned char reason, loop_status;
static int readval(int key, double *v) {
    uint8_t b[64], n;
    int r = ask(0, key, b, sizeof b, &n);
    if (key > 255)
        return r > 3 && b[0] == 0x62 && b[1] == key >> 8 && b[2] == (key & 255) &&
               stats_decode_bmw_did(0x12, key, b + 3, r - 3, v);
    if (r < 3 || b[0] != 0x41 || b[1] != key)
        return 0;
    if (key == 3) {
        if (r != 4) return 0;
        loop_status=b[2];
        if (b[2]!=2) reason=1;
        return b[2]==2;
    }
    if (r != (key == 16 || key == 31 || key == 60 || key == 66 ? 4 : 3))
        return 0;
    if (r == 4 && b[2] == 255 && b[3] == 255)
        return 0;
    return stats_decode_obd_pid(key, b + 2, r - 2, 0, v, NULL);
}
static int did(int idx,int key,int size,uint8_t *b) {
    uint8_t n=0;
    int r=ask(idx,key,b,64,&n);
    return r==size+3 && b[0]==0x62 && b[1]==key>>8 && b[2]==(key&255);
}
static int gear_code(int actual,int slot,int display) {
    if (actual<=2 && slot==actual && display==actual+1)
        return actual==0 ? 3 : actual==1 ? 2 : 1;
    if (actual<3 || actual>9) return 0;
    if (slot==3 && display==4) return actual+2;
    if (slot==4 && (display==4 || display==5)) return (display==4 ? 20 : 30)+actual-2;
    return 0;
}
static uint8_t gearRaw[12];
static int measure(int op, double *v) {
    uint8_t b[64],c[64];
    reason=2; loop_status=0;
    if (op==11) {
        if (!did(0,0x442c,1,b) || !b[3] || b[3]>=254) return 0;
        *v=b[3]; return 1;
    }
    if (op==12) {
        uint64_t start=stats_mono_ms();
        memset(gearRaw,0,sizeof gearRaw);
        if (!did(1,0xda2e,2,b)) return 0;
        gearRaw[0]=1; gearRaw[1]=b[3];gearRaw[2]=b[4];
        put32(gearRaw+4,(unsigned)(stats_mono_ms()-start));
        if (!did(1,0x40c1,1,c)) return 0;
        gearRaw[0]=2;gearRaw[3]=c[3];
        unsigned elapsed=(unsigned)(stats_mono_ms()-start);
        put32(gearRaw+8,elapsed);
        if (elapsed>1000) return 0;
        *v=gear_code(b[3],b[4],c[3]); return *v!=0;
    }

    double a;
    if ((op == 6 || op == 7 || op == 10) && !readval(3, &a))
        return 0;
    reason=3;
    if (!readval(keys[op], v))
        return 0;
    if (op == 1) {
        if (!readval(0x4201, &a))
            return 0;
        *v = (*v - a) / 100;
    }
    return 1;
}
static void scan(int idx, uint8_t *p) {
    uint8_t b[4096], n = 0, mask;
    size_t total, active;
    StatsDtcEntry d[32];
    int r = ask(idx, 0xf186, b, sizeof b, &n);
    if (link_failed)
        return;
    int online = (r >= 4 && b[0] == 0x62 && b[1] == 0xf1 && b[2] == 0x86) || r == STATS_ERR_NRC ||
                 r == STATS_ERR_BUSY;
    r = ask(idx, 0x1902, b, sizeof b, &n);
    int count = r > 0 ? stats_parse_dtc_list(b, r, &mask, &total, &active, d, 32) : -1;
    if (count < 0) {
        p[0] = !online && r == STATS_ERR_TIMEOUT ? 2 : 3;
        p[1] = n;
        p[2] = r < 0 ? -r : 1;
        return;
    }
    p[0] = 1;
    p[1] = mask;
    put32(p + 4, total);
    put32(p + 8, active);
    for (int i = 0; i < count; i++)
        put32(p + 12 + i * 4, d[i].code << 8 | d[i].status);
}
int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    int server = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = CC_SOCKET};
    umask(0077);
    unlink(CC_SOCKET);
    if (bind(server, (void *)&a, sizeof a) || listen(server, 1))
        return 1;
    // Data directory is prepared for the observed HMI uid at install time.
#ifdef __linux__
    struct stat dir;
    if (lstat("/var/local/data/CooperChen", &dir) || !S_ISDIR(dir.st_mode) ||
        chown(CC_SOCKET, dir.st_uid, dir.st_gid))
        return 1;
#endif
    if (chmod(CC_SOCKET, 0600))
        return 1;
    while (g_running) {
        struct pollfd f = {server, POLLIN, 0};
        if (poll(&f, 1, 1000) <= 0)
            continue;
        client = accept(server, NULL, NULL);
        if (client < 0)
            continue;
        struct timeval tv = {2, 0};
        if (setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv)) {
            close(client);
            continue;
        }
        while (g_running) {
            uint8_t b[RESPONSE] = {0};
            size_t used = 0;
            uint64_t start = stats_mono_ms();
            while (used < REQUEST && g_running && stats_mono_ms() - start < 2000) {
                ssize_t n = recv(client, b + used, REQUEST - used, 0);
                if (n <= 0)
                    break;
                used += n;
            }
            if (used != REQUEST || memcmp(b, "CC\2", 3) || !get32(b + 4) || get32(b + 8) != REQUEST ||
                !live())
                break;
            link_failed = 0;
            int op = b[3];
            uint64_t now = stats_mono_ms();
            uint32_t age = (uint32_t)(now - get32(b + 12));
            memset(b + 8, 0, RESPONSE - 8);
            if (age > 750) {
                // Never run an expired command. If the first scan request
                // queued behind cancellation, ask the still-focused UI for
                // a fresh token. No module work or progress for this token.
                if (op != 20 || age > 6000 || !drained_at || now - drained_at > age)
                    break;
                b[8] = REVALIDATE_SCAN;
            } else if (op < 13) {
                double v;
                if (measure(op, &v)) {
                    b[8] = 1;
                    put32(b + 12, (int32_t)(v * 10000));
                }
                if(op==12)memcpy(b+16,gearRaw,12);
                b[9]=b[8]?0:reason; b[10]=loop_status;
            } else if(op>=13 && op<=16){
                static const int keys7[]={0x4205,0xd10d,0xd114,0x48c8},lens[]={87,11,4,7};
                unsigned char nrc=0;
                int r=ask(op==16?0:4,keys7[op-13],b+12,RESPONSE-12,&nrc);
                b[8]=r==lens[op-13]?r:0;b[9]=nrc;
            } else if (op >= 20 && op < 26)
                scan(op - 20, b + 8);
            else
                break;
            if (link_failed || !live() || send(client, b, sizeof b, MSG_DONTWAIT) != sizeof b)
                break;
            if (op == 25)
                break;
            worker_sleep_ms(NULL, 100);
        }
        most_close_ctx(&bus);
        close(client);
    }
    unlink(CC_SOCKET);
    return 0;
}
