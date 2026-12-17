#ifndef MINI_STATS_PROTO_H
#define MINI_STATS_PROTO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* MOST Diagnosis Tunnel constants (verified on 2021 MINI F56 JCW EntryNav2 202005181837) */
#define STATS_MOST_FBLOCK       0x06u
#define STATS_MOST_INST         0xF0u
#define STATS_MOST_FKT          0x050u
#define STATS_MOST_OP_START     0x00u
#define STATS_MOST_SOURCE_HU    0x63u
#define STATS_MOST_ROUTINE_DIAG 0x0F0Bu

/* Exchange return codes */
#define STATS_ERR_UNCERTAIN (-6)
#define STATS_ERR_FORMAT (-5)
#define STATS_ERR_LINK          (-1)  /* transport error or policy violation */
#define STATS_ERR_NRC           (-2)  /* negative UDS response (see *nrc_out) */
#define STATS_ERR_TIMEOUT       (-3)  /* deadline expired */
#define STATS_ERR_BUSY          (-4)  /* NRC 0x21 busyRepeatRequest */

/* Fixed 6-ECU whitelist verified on 2021 MINI F56 JCW */
#define STATS_ECU_COUNT         6
#define STATS_MAX_DTCS_PER_ECU  32

typedef enum {
    STATS_ECU_DME   = 0, /* 0x12 */
    STATS_ECU_EGS   = 1, /* 0x18 */
    STATS_ECU_DSC   = 2, /* 0x29 */
    STATS_ECU_BDC   = 3, /* 0x40 */
    STATS_ECU_KOMBI = 4, /* 0x60 */
    STATS_ECU_HU    = 5  /* 0x63 */
} StatsEcuIndex;

typedef struct {
    uint8_t     addr;
    const char *short_name;
    const char *cn_name;
    unsigned    dtc_timeout_ms;
} StatsEcuMeta;

typedef struct {
    uint32_t code;    /* 24-bit BMW/UDS DTC */
    uint8_t  status;  /* UDS DTC status mask byte */
} StatsDtcEntry;

/* Only selected PIDs, DIDs, and 19 02 AF. */
int stats_is_readonly_req(const uint8_t *req, size_t len);

/* Whitelisted single-ECU address check (0x12, 0x18, 0x29, 0x40, 0x60, 0x63).
 * Returns index 0..5, or -1 if not whitelisted (broadcast 0xDF etc. rejected).
 */
int stats_ecu_index_by_addr(uint8_t addr);
const StatsEcuMeta *stats_ecu_meta(int idx);

uint64_t stats_mono_ms(void);
/* MOST Diagnosis Tunnel framing:
 *   allow_clear_flow == 0: enforces stats_is_readonly_req()
 *   allow_clear_flow != 0: rejected
 * Always enforces whitelisted single-ECU address.
 */
size_t stats_most_frame(uint8_t ecu, const uint8_t *req, size_t req_len,
                        int allow_clear_flow, uint8_t *out, size_t out_cap);

/* Parse MOST 0x06/0xF0 Fkt 0x050 reply payload:
 *   1           : positive tunnel response (sets *inner_out, *inner_len_out, optional *ecu_out)
 *   STATS_ERR_NRC (-2) : tunnel routine refused (7F 31 <nrc>, sets *nrc_out)
 *   0           : unrelated / malformed message
 */
int stats_most_parse(const uint8_t *msg, size_t msg_len,
                     uint8_t *ecu_out,
                     const uint8_t **inner_out, size_t *inner_len_out,
                     uint8_t *nrc_out);

/* Parse UDS 59 02 <availMask> [DTC3 status1]... reply.
 * Returns stored count (>=0), or -1 if malformed.
 */
int stats_parse_dtc_list(const uint8_t *reply, size_t reply_len,
                         uint8_t *avail_mask_out,
                         size_t *total_count_out,
                         size_t *active_count_out,
                         StatsDtcEntry *entries, size_t max_entries);

/* Decode BMW UDS 0x22 DID payload (bytes AFTER 62 <hi> <lo>).
 * Automatically masks off-engine 0xFF / 0xFFFF sentinels (returns 0).
 */
int stats_decode_bmw_did(uint8_t ecu, uint16_t did,
                         const uint8_t *payload, size_t payload_len,
                         double *val_out);

/* Decode OBD-II Mode 01 PID payload (bytes AFTER 41 <pid>).
 * Returns 1 if decoded and valid, 0 if invalid/sentinel.
 */
int stats_decode_obd_pid(uint8_t pid,
                         const uint8_t *payload, size_t payload_len,
                         int engine_running,
                         double *val_out, double *aux_out);


#ifdef __cplusplus
}
#endif

#endif /* MINI_STATS_PROTO_H */
