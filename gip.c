/* gip.c - see gip.h. Offsets taken from the Linux xpad driver's xpadone_process_packet(). */
#include "gip.h"
#include <string.h>

enum gip_pkt_type gip_packet_type(uint16_t vid, uint16_t pid, uint16_t bcd)
{
    if (vid == XBOX_VID && pid == XBOX_ELITE2_PID) {
        if (bcd < 0x0500) return GIP_PKT_XBE2_FW_OLD;
        if (bcd < 0x050b) return GIP_PKT_XBE2_FW_5_EARLY;
        return GIP_PKT_XBE2_FW_5_11;
    }
    return GIP_PKT_XB;
}

size_t gip_build_init(int step, uint8_t seq, uint8_t out[GIP_MAX_OUT])
{
    switch (step) {
    case 0: { /* xboxone_power_on */
        static const uint8_t p[] = { GIP_CMD_POWER, GIP_OPT_INTERNAL, 0, 1, 0x00 };
        memcpy(out, p, sizeof p); out[2] = seq; return sizeof p; }
    case 1: { /* xboxone_s_init (needed when pad was last used over Bluetooth) */
        static const uint8_t p[] = { GIP_CMD_POWER, GIP_OPT_INTERNAL, 0, 0x0f, 0x06 };
        memcpy(out, p, sizeof p); out[2] = seq; return sizeof p; }
    case 2: { /* extra_input_packet_init: enables paddle data. Linux overwrites byte 2 with seq. */
        static const uint8_t p[] = { 0x4d, 0x10, 0x01, 0x02, 0x07, 0x00 };
        memcpy(out, p, sizeof p); out[2] = seq; return sizeof p; }
    }
    return 0;
}

size_t gip_build_guide_ack(uint8_t seq, uint8_t out[GIP_MAX_OUT])
{
    static const uint8_t p[] = { GIP_CMD_ACK, GIP_OPT_INTERNAL, 0, 9,
                                 0x00, GIP_CMD_VIRTUAL_KEY, GIP_OPT_INTERNAL, 0x02,
                                 0x00, 0x00, 0x00, 0x00, 0x00 };
    memcpy(out, p, sizeof p); out[2] = seq; return sizeof p;
}

static int16_t s16(const uint8_t *p) { return (int16_t)(uint16_t)(p[0] | (p[1] << 8)); }
static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
#define BIT(n) (1u << (n))

int gip_parse(const uint8_t *d, size_t len, enum gip_pkt_type t,
              struct gip_state *st, int *need_ack, uint8_t *ack_seq)
{
    *need_ack = 0;
    if (len < 1) return 0;

    if (d[0] == GIP_CMD_VIRTUAL_KEY) {          /* guide button */
        if (len < 5) return 0;
        if (d[1] == (GIP_OPT_ACK | GIP_OPT_INTERNAL)) { *need_ack = 1; *ack_seq = d[2]; }
        st->guide = (d[4] & 0x03) != 0;
        return 1;
    }

    if (d[0] == GIP_CMD_FIRMWARE) {             /* fw 5.11+: paddles in their own packet */
        if (t != GIP_PKT_XBE2_FW_5_11 || len < 20) return 0;
        uint8_t pad = d[18];
        st->paddle_profile = d[19];
        if (d[19] != 0) pad = 0;
        for (int i = 0; i < 4; i++) st->paddle[i] = (pad >> i) & 1;
        return 1;
    }

    if (d[0] == GIP_CMD_INPUT) {
        if (len < 18) return 0;
        st->start = !!(d[4] & BIT(2));  st->back = !!(d[4] & BIT(3));
        st->a = !!(d[4] & BIT(4));      st->b = !!(d[4] & BIT(5));
        st->x = !!(d[4] & BIT(6));      st->y = !!(d[4] & BIT(7));
        st->up = !!(d[5] & BIT(0));     st->down = !!(d[5] & BIT(1));
        st->left = !!(d[5] & BIT(2));   st->right = !!(d[5] & BIT(3));
        st->lb = !!(d[5] & BIT(4));     st->rb = !!(d[5] & BIT(5));
        st->l3 = !!(d[5] & BIT(6));     st->r3 = !!(d[5] & BIT(7));
        st->lt = u16(d + 6);  st->rt = u16(d + 8);
        st->lx = s16(d + 10); st->ly = s16(d + 12);
        st->rx = s16(d + 14); st->ry = s16(d + 16);

        /* paddles for older Elite 2 firmware live in the main packet */
        if (t == GIP_PKT_XBE2_FW_OLD && len > 19) {
            uint8_t pad = d[18]; st->paddle_profile = d[19]; if (d[19]) pad = 0;
            for (int i = 0; i < 4; i++) st->paddle[i] = (pad >> i) & 1;
        } else if (t == GIP_PKT_XBE2_FW_5_EARLY && len > 23) {
            uint8_t pad = d[22]; st->paddle_profile = d[23]; if (d[23]) pad = 0;
            for (int i = 0; i < 4; i++) st->paddle[i] = (pad >> i) & 1;
        }
        return 1;
    }
    return 0;
}

static uint8_t stick8(int16_t v) { return (uint8_t)(((int)v + 32768) >> 8); }

int gip_to_ps3(const struct gip_state *s, uint16_t b[24])
{
    memset(b, 0, 24 * sizeof(uint16_t));
    uint16_t d1 = 0, d2 = 0;

    /* digital1: SELECT 01, L3 02, R3 04, START 08, UP 10, RIGHT 20, DOWN 40, LEFT 80 */
    if (s->back)  d1 |= 0x01;  if (s->l3)    d1 |= 0x02;
    if (s->r3)    d1 |= 0x04;  if (s->start) d1 |= 0x08;
    if (s->up)    d1 |= 0x10;  if (s->right) d1 |= 0x20;
    if (s->down)  d1 |= 0x40;  if (s->left)  d1 |= 0x80;

    /* digital2: L2 01, R2 02, L1 04, R1 08, TRI 10, CIRCLE 20, CROSS 40, SQUARE 80 */
    uint8_t lt8 = (uint8_t)(s->lt >> 2), rt8 = (uint8_t)(s->rt >> 2);
    if (lt8 > 0) d2 |= 0x01;  if (rt8 > 0) d2 |= 0x02;   /* same rule as the 360 path */
    if (s->lb) d2 |= 0x04;       if (s->rb) d2 |= 0x08;
    if (s->y)  d2 |= 0x10;       if (s->b)  d2 |= 0x20;   /* Y->Triangle, B->Circle */
    if (s->a)  d2 |= 0x40;       if (s->x)  d2 |= 0x80;   /* A->Cross, X->Square */

    /* b[0] (PS button flag) is set by the caller from st->guide; b[1] stays 0 like the Xbox 360 path */
    b[2] = d1;  b[3] = d2;
    b[4] = stick8(s->rx);  b[5] = (uint8_t)(255 - stick8(s->ry));   /* Y: up positive -> PS3 0 = up */
    b[6] = stick8(s->lx);  b[7] = (uint8_t)(255 - stick8(s->ly));

    /* pressure bytes: [8]=RIGHT [9]=LEFT [10]=UP [11]=DOWN [12]=TRI [13]=CIR [14]=CRO [15]=SQU
       [16]=L1 [17]=R1 [18]=L2 [19]=R2 */
    b[8]  = s->right ? 0xFF : 0;  b[9]  = s->left ? 0xFF : 0;
    b[10] = s->up    ? 0xFF : 0;  b[11] = s->down ? 0xFF : 0;
    b[12] = s->y ? 0xFF : 0;  b[13] = s->b ? 0xFF : 0;
    b[14] = s->a ? 0xFF : 0;  b[15] = s->x ? 0xFF : 0;
    b[16] = s->lb ? 0xFF : 0; b[17] = s->rb ? 0xFF : 0;
    b[18] = lt8;  b[19] = rt8;           /* analog triggers -> L2/R2 pressure */
    b[20] = b[21] = b[22] = b[23] = 0x0200;   /* sixaxis centre (unused) */
    return 24;
}
