/*
 * gip.h - portable Xbox One / Elite Series 2 (GIP) protocol layer for a PS3 plugin.
 * No OS or SDK dependencies. Ported from the Linux xpad driver (GPL-2.0-or-later),
 * so this file is GPL-2.0-or-later too.
 */
#ifndef GIP_H
#define GIP_H

#include <stdint.h>
#include <stddef.h>

#define GIP_CMD_ACK         0x01
#define GIP_CMD_POWER       0x05
#define GIP_CMD_VIRTUAL_KEY 0x07
#define GIP_CMD_FIRMWARE    0x0c
#define GIP_CMD_INPUT       0x20

#define GIP_OPT_ACK         0x10
#define GIP_OPT_INTERNAL    0x20

#define XBOX_VID            0x045e
#define XBOX_ELITE2_PID     0x0b00

/* Elite 2 packet layouts, chosen from bcdDevice (firmware) */
enum gip_pkt_type { GIP_PKT_XB = 0, GIP_PKT_XBE2_FW_OLD, GIP_PKT_XBE2_FW_5_EARLY, GIP_PKT_XBE2_FW_5_11 };

#define GIP_NUM_INIT_PACKETS 3   /* power_on, s_init, extra_input for Elite 2 */
#define GIP_MAX_OUT          16

struct gip_state {
    /* digital */
    uint8_t  a, b, x, y, lb, rb, l3, r3, start, back, guide;
    uint8_t  up, down, left, right;
    uint8_t  paddle[4];              /* P1..P4 (upper right, lower right, upper left, lower left) */
    uint8_t  paddle_profile;         /* nonzero = custom profile active -> paddles muted */
    /* analog */
    int16_t  lx, ly, rx, ry;         /* GIP convention: Y positive = up */
    uint16_t lt, rt;                 /* 0..1023 */
};

enum gip_pkt_type gip_packet_type(uint16_t vid, uint16_t pid, uint16_t bcd_device);

/* Build init packet `step` (0..GIP_NUM_INIT_PACKETS-1) into out; returns length. */
size_t gip_build_init(int step, uint8_t seq, uint8_t out[GIP_MAX_OUT]);

/* Build the ack required after a guide-button (virtual key) report. */
size_t gip_build_guide_ack(uint8_t seq, uint8_t out[GIP_MAX_OUT]);

/*
 * Feed one interrupt-IN packet. Updates st.
 * Returns 1 if st changed and should be pushed to the pad layer,
 * and sets *need_ack (+ *ack_seq) if the caller must send gip_build_guide_ack().
 */
int gip_parse(const uint8_t *d, size_t len, enum gip_pkt_type t,
              struct gip_state *st, int *need_ack, uint8_t *ack_seq);

/* PS3 CellPadData button words. b[] is uint16_t[24]; returns 24 (the len field). */
int gip_to_ps3(const struct gip_state *st, uint16_t b[24]);

#endif
