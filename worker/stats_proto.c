#define _POSIX_C_SOURCE 200809L
#include "stats_proto.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static const StatsEcuMeta k_ecu_meta[STATS_ECU_COUNT] = {
    {0x12u, "DME", "发动机控制", 2500u},   {0x18u, "EGS", "变速箱", 2500u},
    {0x29u, "DSC", "车身稳定系统", 5500u}, /* Verified ~3.48 s on F56 JCW */
    {0x40u, "BDC", "车身域控制器", 3500u}, {0x60u, "KOMBI", "组合仪表", 2500u},
    {0x63u, "HU", "车机主机", 2500u},
};

int stats_ecu_index_by_addr(uint8_t addr) {
    int i;
    for (i = 0; i < STATS_ECU_COUNT; ++i) {
        if (k_ecu_meta[i].addr == addr) {
            return i;
        }
    }
    return -1;
}

const StatsEcuMeta *stats_ecu_meta(int idx) {
    if (idx < 0 || idx >= STATS_ECU_COUNT) {
        return NULL;
    }
    return &k_ecu_meta[idx];
}

int stats_is_readonly_req(const uint8_t *req, size_t len) {
    if (!req || len < 2u) {
        return 0;
    }
    if (req[0] == 1 && len == 2) {
        switch (req[1]) {
        case 3:
        case 4:
        case 6:
        case 7:
        case 15:
        case 16:
        case 31:
        case 60:
        case 66:
            return 1;
        }
    }
    if (req[0] == 0x22 && len == 3) {
        switch ((req[1] << 8) | req[2]) {
        case 0xf186:
        case 0x4201:
        case 0x48c8: case 0xd10d: case 0xd114: case 0x442c: case 0xda2e: case 0x40c1:
        case 0x4205:
        case 0x586f:
        case 0x5889:
            return 1;
        }
    }
    if (req[0] == 0x19 && len == 3 && req[1] == 2 && req[2] == 0xaf)
        return 1;
    return 0;
}

uint64_t stats_mono_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

size_t stats_most_frame(uint8_t ecu, const uint8_t *req, size_t req_len, int allow_clear_flow, uint8_t *out,
                        size_t out_cap) {
    int ok;
    if (stats_ecu_index_by_addr(ecu) < 0) {
        return 0;
    }
    ok = !allow_clear_flow && stats_is_readonly_req(req, req_len);
    int egs = ok && req_len==3 && req[0]==0x22 &&
        ((req[1]==0xda && req[2]==0x2e) || (req[1]==0x40 && req[2]==0xc1));
    if (egs && ecu!=0x18) return 0;
    int kombi=ok && req_len==3 && req[0]==0x22 && ((req[1]==0xd1 && (req[2]==13 || req[2]==20)) ||
                 (ecu==0x60 && req[1]==66 && req[2]==5));
    if(kombi && ecu!=0x60)return 0;
    if (!kombi && !egs && ecu != 0x12 && ok && req[0] != 0x19 && !(req[0] == 0x22 && req[1] == 0xf1 && req[2] == 0x86))
        return 0;
    if (!ok || !out || 9u + req_len > out_cap || req_len > 0xFFFFu) {
        return 0;
    }
    out[0] = (uint8_t)STATS_MOST_SOURCE_HU;
    out[1] = (uint8_t)STATS_MOST_INST;
    out[2] = 0x31u;
    out[3] = 0x01u;
    out[4] = (uint8_t)(STATS_MOST_ROUTINE_DIAG >> 8);
    out[5] = (uint8_t)(STATS_MOST_ROUTINE_DIAG & 0xFFu);
    out[6] = ecu;
    out[7] = (uint8_t)(req_len >> 8);
    out[8] = (uint8_t)(req_len & 0xFFu);
    memcpy(out + 9, req, req_len);
    return 9u + req_len;
}

int stats_most_parse(const uint8_t *msg, size_t msg_len, uint8_t *ecu_out, const uint8_t **inner_out,
                     size_t *inner_len_out, uint8_t *nrc_out) {
    size_t inner_len;
    if (!msg) {
        return 0;
    }
    if (msg_len >= 5u && msg[2] == 0x7Fu && msg[3] == 0x31u) {
        if (nrc_out) {
            *nrc_out = msg[4];
        }
        return STATS_ERR_NRC;
    }
    if (msg_len < 9u || msg[2] != 0x71u || msg[3] != 0x01u ||
        msg[4] != (uint8_t)(STATS_MOST_ROUTINE_DIAG >> 8) ||
        msg[5] != (uint8_t)(STATS_MOST_ROUTINE_DIAG & 0xFFu)) {
        return 0;
    }
    inner_len = ((size_t)msg[7] << 8) | (size_t)msg[8];
    if (inner_len != msg_len - 9u) {
        return 0;
    }
    if (ecu_out) {
        *ecu_out = msg[6];
    }
    if (inner_out) {
        *inner_out = msg + 9;
    }
    if (inner_len_out) {
        *inner_len_out = inner_len;
    }
    return 1;
}

int stats_parse_dtc_list(const uint8_t *reply, size_t reply_len, uint8_t *avail_mask_out,
                         size_t *total_count_out, size_t *active_count_out, StatsDtcEntry *entries,
                         size_t max_entries) {
    size_t pos;
    size_t total = 0;
    size_t active = 0;
    size_t stored = 0;

    if (!reply || reply_len < 3u || (reply_len - 3) % 4 || reply[0] != 0x59u || reply[1] != 0x02u) {
        return -1;
    }
    if (avail_mask_out) {
        *avail_mask_out = reply[2];
    }
    for (int rank = 1; rank >= 0; --rank)
        for (pos = 3u; pos + 4u <= reply_len; pos += 4u) {
            uint32_t code =
                ((uint32_t)reply[pos] << 16) | ((uint32_t)reply[pos + 1u] << 8) | (uint32_t)reply[pos + 2u];
            uint8_t status = reply[pos + 3u];
            if ((status & reply[2] & 1) != rank)
                continue;
            if (rank) {
                active++;
            }
            if (entries && stored < max_entries) {
                entries[stored].code = code;
                entries[stored].status = status;
                stored++;
            }
            total++;
        }
    if (total_count_out) {
        *total_count_out = total;
    }
    if (active_count_out) {
        *active_count_out = active;
    }
    return (int)stored;
}

int stats_decode_bmw_did(uint8_t ecu, uint16_t did, const uint8_t *payload, size_t payload_len,
                         double *val_out) {
    double v = 0.0;
    int ok = 0;
    if (!payload || payload_len == 0) {
        return 0;
    }
    if (ecu == 0x12u) {
        switch (did) {
        case 0x4201u: /* Ambient pressure (kPa) */
            if (payload_len == 2u) {
                unsigned r = ((unsigned)payload[0] << 8) | payload[1];
                if (r != 0xFFFFu) {
                    v = r / 256.0;
                    if (v >= 40.0 && v <= 115.0)
                        ok = 1;
                }
            }
            break;
        case 0x4205u: /* Boost absolute (kPa) */
            if (payload_len == 2u) {
                unsigned r = ((unsigned)payload[0] << 8) | payload[1];
                if (r != 0xFFFFu) {
                    v = r / 128.0;
                    if (v >= 20.0 && v <= 450.0)
                        ok = 1;
                }
            }
            break;
        case 0x5889u: /* Actual Lambda (0xFFFF = sentinel when off) */
            if (payload_len == 2u) {
                unsigned r = ((unsigned)payload[0] << 8) | payload[1];
                if (r != 0xFFFFu) {
                    v = r * 16.0 / 65535.0;
                    if (v >= 0.5 && v <= 2.5)
                        ok = 1;
                }
            }
            break;
        case 0x586Fu: /* Engine oil pressure (bar) */
            if (payload_len == 2u) {
                unsigned r = ((unsigned)payload[0] << 8) | payload[1];
                if (r != 0xFFFFu) {
                    v = r / 1000.0;
                    if (v >= 0.0 && v <= 20.0)
                        ok = 1;
                }
            }
            break;
        default:
            break;
        }
    }
    if (ok && val_out) {
        *val_out = v;
    }
    return ok;
}

int stats_decode_obd_pid(uint8_t pid, const uint8_t *payload, size_t payload_len, int engine_running,
                         double *val_out, double *aux_out) {
    double v = 0.0;
    double aux = 0.0;
    int ok = 0;
    unsigned a, b;

    if (!payload || payload_len == 0) {
        return 0;
    }
    a = payload[0];
    b = (payload_len >= 2u) ? payload[1] : 0u;
    switch (pid) {
    case 0x04u: /* Calculated engine load (%) */
        v = a * 100.0 / 255.0;
        ok = 1;
        break;
    case 0x06u: /* STFT Bank 1 (%) */
        v = a * (100.0 / 128.0) - 100.0;
        ok = 1;
        break;
    case 0x07u: /* LTFT Bank 1 (%) - 0xFF when engine off is observed B48 sentinel */
        if (!engine_running && a == 0xFFu) {
            return 0;
        }
        v = a * (100.0 / 128.0) - 100.0;
        ok = 1;
        break;
    case 0x0Fu: /* Intake air temp (C) */
        v = (double)a - 40.0;
        ok = 1;
        break;
    case 0x10u: /* MAF (g/s) */
        if (payload_len >= 2u) {
            v = ((a << 8) | b) * 0.01;
            ok = 1;
        }
        break;
    case 0x1Fu: /* Run time since engine start (s) */
        if (payload_len >= 2u) {
            v = (double)((a << 8) | b);
            ok = 1;
        }
        break;
    case 0x3Cu: /* Catalyst temp B1S1 (C) */
        if (payload_len >= 2u) {
            unsigned raw = (a << 8) | b;
            if (raw != 0xFFFFu) {
                v = raw * 0.1 - 40.0;
                ok = 1;
            }
        }
        break;
    case 0x42u: /* Control module voltage (V) */
        if (payload_len >= 2u) {
            v = ((a << 8) | b) * 0.001;
            ok = 1;
        }
        break;
    default:
        break;
    }

    if (ok) {
        if (val_out)
            *val_out = v;
        if (aux_out)
            *aux_out = aux;
    }
    return ok;
}
