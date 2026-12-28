/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: 2026 Sasha Kot */
/* obbt, Apple N1: the ACIPC 0x300 layouts (design 5.3-5.5), the ring map and the memory layout of the driver's one common buffer, ring index
 * arithmetic, encoders and decoders. No MMIO, no allocation, no globals but const tables.
 * The reference that ran on hardware is openboot/src/wlan_up.c (bt_td, bt_open, bt_msg, cmd_fn's context info; runs wlan2-g3, i2, i8). */
#ifndef OBBT_ACIPC_H
#define OBBT_ACIPC_H

#include "obbt_os.h"

/* ---- BAR0 registers (design 5.1) ---------------------------------------------------------------------------------------------------- */
#define OBBT_R_IPC_STATUS 0x00u
#define OBBT_R_CTX_LO 0x04u
#define OBBT_R_CTX_HI 0x08u
#define OBBT_R_WIN_LO 0x0cu
#define OBBT_R_WIN_HI 0x10u
#define OBBT_R_WIN_SIZE 0x14u
#define OBBT_R_EXEC_STAGE 0x18u
#define OBBT_R_DOORBELL(sel) (0x1000u + 4u * (u32)(sel))
#define OBBT_R_IPC_CONTROL 0x107cu
#define OBBT_EXEC_OS 2u
#define OBBT_EXEC_ABORT 3u

/* ---- layout of the common buffer ---------------------------------------------------------------------------------------------------- */
#define OBBT_CTX_SIZE 0x68u
#define OBBT_PERIPH_OFF 0x68u /* 16 bytes, the module writes */
#define OBBT_NTR 16u          /* transfer-ring index slots */
#define OBBT_NCR 1u           /* completion-ring index slots (the message completion ring) */
/* index arrays, u16 each, as wlan_up.c lays them out (bt_idx) */
#define OBBT_IDX_CR_HEAD 0x78u /* module writes */
#define OBBT_IDX_TR_TAIL 0x7au /* module writes, 16 slots */
#define OBBT_IDX_CR_TAIL 0x9au /* host writes */
#define OBBT_IDX_TR_HEAD 0x9cu /* host writes, 16 slots */
#define OBBT_MTR_OFF 0x1000u   /* message transfer ring: 16 x 16 */
#define OBBT_MCR_OFF 0x2000u   /* message completion ring: 16 x (16 + 16 footer) */
#define OBBT_MSG_OFF 0x3000u   /* message buffers: 16 x 0x40 */
#define OBBT_MSG_N 16u
#define OBBT_MSG_BUF 0x40u
#define OBBT_MCR_ESZ 32u
#define OBBT_RING0_OFF 0x4000u /* the first opened ring; the others follow page aligned (obbt_layout) */

/* ---- the rings of v1 (design 5.5) --------------------------------------------------------------------------------------------------- */
enum obbt_ring_ix { OBBT_HCI_RX, OBBT_ACL_RX, OBBT_LE_RX, OBBT_SCO_RX, OBBT_HCI_TX, OBBT_ACL_TX, OBBT_LE_TX, OBBT_SCO_TX, OBBT_NRINGS };
struct obbt_ring_def {
    u8 id;      /* ring id == index slot == doorbell selector */
    u8 n;       /* elements; holds n - 1 */
    u16 footer; /* footer bytes; element = 16 + footer */
    u8 rx;      /* module to host */
};
/* in the open order: receive rings first, then transmit (design 5.5) */
extern const struct obbt_ring_def obbt_rings[OBBT_NRINGS];
/* offset of each ring's elements in the common buffer and the buffer's total size (page multiple). Returns the size. */
u32 obbt_layout(u32 off[OBBT_NRINGS]);
OBBT_INLINE u32 obbt_esz(const struct obbt_ring_def *r) { return 16u + r->footer; }

/* ---- the transport outside a device instance and across D3 ------------------------------------------------------------------------ */
/* The module's main stage cannot be stopped and started again without a function reset (macOS writes ipc_control 1 and 2 and nothing else, and resets the
 * function; AirshipDK update_ipc_control_register). So D0 exit leaves the transport running and parks it: the host's indices of every ring go into a record in
 * the last page of the common buffer (the rings are in place: their elements are in the buffer already), the buffer is never freed, and the next D0 entry of
 * this or of a later device instance (which finds the buffer by an address the driver keeps in a volatile registry key) goes on with the rings. */
#define OBBT_KEEP_SZ 0x1000u       /* the record's page, after the rings: the buffer is obbt_layout() + OBBT_KEEP_SZ bytes */
#define OBBT_KEEP_MAGIC 0x4b54424fu /* "OBTK" */
#define OBBT_KEEP_VER 1u           /* changes with this record, the ring table or the layout */
enum { OBBT_KEEP_IDLE = 0,   /* the module never got the buffer */
       OBBT_KEEP_LIVE = 1,   /* a device instance in D0 runs the transport (or went away without parking it) */
       OBBT_KEEP_PARKED = 2 }; /* nobody runs it: the record is the rings' state */
struct obbt_keep {
    u32 magic, ver, size, state; /* size: the whole buffer */
    u64 va, pa, dev;             /* the buffer: kernel, physical and device address */
    u16 mtrHead, mcrTail;
    u16 head[OBBT_NRINGS], tail[OBBT_NRINGS];
    u32 parks;
};
/* why a parked transport cannot be taken over (0: it can): the record is this build's and parked, the indices the host writes are the record's, and the
 * module's are inside what the host queued. buf = the common buffer, size = its size. */
u32 obbt_keep_check(const struct obbt_keep *k, const u8 *buf, u32 size);
/* what a start does with the function as it finds it */
enum { OBBT_START_COLD, OBBT_START_WARM, OBBT_START_NONE };
OBBT_INLINE u32 obbt_start_mode(u32 exec_stage, u32 ipc_status, u32 keep_check)
{
    if (exec_stage != OBBT_EXEC_OS)
        return OBBT_START_NONE;
    if (ipc_status == 0)
        return OBBT_START_COLD;
    return ipc_status == 2 && keep_check == 0 ? OBBT_START_WARM : OBBT_START_NONE;
}

/* ---- index arithmetic --------------------------------------------------------------------------------------------------------------- */
OBBT_INLINE u16 obbt_next(u16 i, u16 n) { return (u16)(i + 1u == n ? 0u : i + 1u); }
/* elements between tail and head (head ahead of tail, both < n) */
OBBT_INLINE u16 obbt_used(u16 head, u16 tail, u16 n) { return (u16)(head >= tail ? head - tail : head + n - tail); }
/* elements the host may still queue: a ring of n holds n - 1 */
OBBT_INLINE u16 obbt_room(u16 head, u16 tail, u16 n) { return (u16)(n - 1u - obbt_used(head, tail, n)); }
/* 1 when a module-written index `mod` is valid for a ring whose host tail is `tail` and host head `head`: below n and inside
 * [tail, head] going forward (the module cannot pass what the host queued). */
int obbt_index_ok(u16 mod, u16 tail, u16 head, u16 n);

/* ---- encoders and decoders ---------------------------------------------------------------------------------------------------------- */
/* the 0x68-byte context info at ctx (the whole first 0x100 bytes are cleared); dev = device address of the common buffer */
void obbt_ctx_build(u8 *ctx, u64 dev);
/* the footer size field of an open message under the ring_header_footer_scaling erratum: value (4-byte units shifted right by their
 * trailing zero bits, at most 4) and shift */
void obbt_size_field(u32 bytes, u8 *value, u8 *shift);
#define OBBT_OPEN_LEN 0x34u
/* the transfer-ring open message for an in-place ring, MSI vector 0 */
void obbt_open_msg(u8 m[OBBT_OPEN_LEN], const struct obbt_ring_def *r, u64 ring_dev);
/* a 16-byte transfer descriptor: u8 flags, u24 length, u64 address, u16 tag, chain 0, status 0 */
#define OBBT_TD_OOL 1u    /* payload at the address */
#define OBBT_TD_INLINE 2u /* payload in the footer */
#define OBBT_NO_ADDR 0xffffffffffffffffull
void obbt_td(u8 *e, u8 flags, u32 len, u64 addr, u16 tag);
/* status byte (element +15, completion +1): bits 3:1 code, 2 = completed */
OBBT_INLINE int obbt_status_ok(u8 st) { return ((st >> 1) & 7u) == 2u; }
struct obbt_cd { u8 flags, status; u16 ring, tag; u32 len; u16 count; };
void obbt_cd_decode(const u8 *cd, struct obbt_cd *out);
/* an in-place element the module filled: 0 and the payload (in the footer) and its length, or -1 when the length exceeds the footer
 * or the status is not "completed" (*st gets the status byte either way) */
int obbt_elem_payload(const u8 *e, u32 footer, const u8 **data, u32 *len, u8 *st);

#endif
