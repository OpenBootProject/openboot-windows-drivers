/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: 2026 Sasha Kot */
/* obbt core: HCI packets, the BthX buffer rules, the ACL router, audio links, SCO and _DSD. No MMIO, no allocation, no globals but const tables.
 * The packets are framed for the rings of the Apple N1 (chips/apple-n1/obbt_acipc.h, no H4 byte), the one transport there is. */
#ifndef OBBT_CORE_H
#define OBBT_CORE_H

#include "obbt_acipc.h"

/* ---- HCI over the rings ------------------------------------------------------------------------------------------------------------- */
enum { OBBT_PKT_CMD = 1, OBBT_PKT_ACL = 2, OBBT_PKT_EVT = 4 }; /* BthX BTHX_HCI_PACKET_TYPE */
/* an HCI command (opcode, plen, params) into an hci-tx element's footer, with its descriptor; returns the length or 0 when it does
 * not fit the footer */
u32 obbt_cmd_elem(u8 *e, u32 footer, u16 tag, u16 opcode, const u8 *params, u8 plen);
/* a host-to-module packet (already framed HCI command or ACL) into an element; 0 when it does not fit */
u32 obbt_pkt_elem(u8 *e, u32 footer, u16 tag, const u8 *pkt, u32 len);
/* The module's own connection mode (bt11, acib 27.0.1 handlers at 0x81341c / 0x8130e4 / 0x805a40): its start and every HCI_Reset turn a
 * vendor feature on in which the standard HCI_Create_Connection answers Command Disallowed (0x0c) and the host is expected to connect
 * with the vendor command 0xff7b. Vendor command 0xff77 with one byte 0 turns the feature off: the standard command is accepted. A
 * standard host (bthport) knows neither, so the transport sends 0xff77 00 once the Command Complete of an HCI_Reset has come up (the module
 * runs its init again some 10 ms after it took the reset: 0xff77 queued right behind the reset command is answered before that and undone)
 * and ahead of every HCI_Create_Connection the host sends. */
#define OBBT_OP_RESET 0x0c03u
#define OBBT_OP_CREATE_CONN 0x0405u
#define OBBT_OP_CONN_MODE 0xff77u
/* the opcode of a framed HCI command, 0 when it is too short */
OBBT_INLINE u16 obbt_cmd_opcode(const u8 *cmd, u32 len) { return (u16)(cmd && len >= 3 ? cmd[0] | cmd[1] << 8 : 0); }
/* 1 when an event passed up is worth a log line of its own: connection set-up and tear-down, authentication, encryption, pairing,
 * hardware error, a Command Status or Command Complete that reports a failure. *show = how many bytes may be logged (a Link Key
 * Notification's key and an LE long term key request never are). */
int obbt_evt_notable(const u8 *evt, u32 len, u32 *show);
/* 1 when evt is Command Complete for opcode (status in *status), 2 when it is Command Status for it, else 0 */
int obbt_cmd_done(const u8 *evt, u32 len, u16 opcode, u8 *status);

/* ---- BthX buffers (WDK km/bthxddi.h; the serialhcibus sample's size rules) --------------------------------------------------------- */
#define OBBT_BTHX_HDR 5u /* BTHX_HCI_READ_WRITE_CONTEXT (packed): u32 DataLen, u8 Type, Data */
/* WRITE_HCI: input >= 5 + DataLen, output exactly 4; type command (DataLen = 3 + plen) or ACL (DataLen = 4 + u16 length, <= max_acl).
 * 0 and *type, *data, *len filled, or -1. */
int obbt_bthx_write(const void *in, u32 insize, u32 outsize, u32 max_acl, u8 *type, const u8 **data, u32 *len);
/* READ_HCI: input exactly 4 bytes, event or ACL; output >= 5. 0 and *type, or -1. */
int obbt_bthx_read(const void *in, u32 insize, u32 outsize, u8 *type);
/* fill a READ_HCI output; 0 and *written = 5 + len, or -1 when it does not fit */
int obbt_bthx_fill(void *out, u32 outsize, u8 type, const u8 *data, u32 len, u32 *written);
/* event and ACL self-consistency (event: 2 + plen; ACL: 4 + u16 length) */
int obbt_evt_ok(const u8 *evt, u32 len);
int obbt_acl_ok(const u8 *acl, u32 len);

/* ---- ACL router (design 10) --------------------------------------------------------------------------------------------------------- */
struct obbt_router { u8 le[4096 / 8]; };
/* updates the table from an event passed up: LE (Enhanced) Connection Complete marks the handle LE, Connection Complete BR/EDR,
 * Disconnection Complete frees it */
void obbt_router_event(struct obbt_router *r, const u8 *evt, u32 len);
/* the transmit ring for an outgoing ACL packet: OBBT_LE_TX for an LE handle, else OBBT_ACL_TX */
enum obbt_ring_ix obbt_router_acl(const struct obbt_router *r, const u8 *acl, u32 len);

/* ---- audio links (bt12) -------------------------------------------------------------------------------------------------------------- */
/* latency buckets in microseconds: below 1, 2, 4, 8, 16, 32, 64 ms and the rest; max = the largest value seen */
#define OBBT_HIST_N 8u
struct obbt_hist { u32 b[OBBT_HIST_N]; u32 max; };
void obbt_hist_add(struct obbt_hist *h, u64 us);
/* a bitmap over the 12-bit connection handles */
#define OBBT_HANDLE_MAP 512u
int obbt_handle_get(const u8 *map, u16 h);
void obbt_handle_set(u8 *map, u16 h, int on);
u16 obbt_acl_handle(const u8 *acl, u32 len);
/* 1 when an ACL packet (either direction) begins with an L2CAP Connection Request for PSM 0x0019 (AVDTP): its handle is an audio link from then on */
int obbt_acl_avdtp_conn(const u8 *acl, u32 len);
/* an AVDTP START (7) or SUSPEND (9) on an audio link, recognised by its shape (the channel id is not tracked): the signal id for a command, 0x100 | id for
 * its accept, 0x200 | id for its reject, 0 for anything else */
int obbt_acl_avdtp_sig(const u8 *acl, u32 len);
/* an A2DP media packet with whole SBC frames (RTP header, one byte frame count): 0 and the number of frames, how many of them are loud (a scale factor of
 * OBBT_SBC_LOUD or more: digital silence and dither are 0 or 1) and the first and last loud frame's index in the packet; -1 when it is not such a packet */
#define OBBT_SBC_LOUD 3u
int obbt_acl_sbc(const u8 *acl, u32 len, u32 *frames, u32 *loud, u32 *first, u32 *last);
/* The host (bthport) allows sniff mode on an idle link (HCI_Write_Link_Policy_Settings, bit 2) and puts the link into sniff with an interval of 0.75 .. 1 s;
 * a headset asks for sniff itself as well. Every audio start then begins with HCI_Exit_Sniff_Mode and waits for the next sniff anchor: 150 .. 445 ms in the
 * bt11 trace before AVDTP START goes out, most of a short sound. For an audio link the settings go to the controller with bit 2 clear: neither side's sniff
 * request is accepted and the link stays active. Rewrites cmd in place; 1 when it changed. */
#define OBBT_OP_WRITE_LINK_POLICY 0x080du
int obbt_cmd_nosniff(u8 *cmd, u32 len, const u8 *audio);
/* The link policy does not stop the host's own HCI_Sniff_Mode (run bt12-obbt108: policy written without the sniff bit, Sniff_Mode accepted, Mode Change to sniff
 * with 990 ms). For an audio link the command (opcode 0x0803, plen 10: handle, max interval, min interval, attempt, timeout, in slots) goes out with a short
 * interval instead, so the link still sleeps between anchors but leaves sniff within one of them: max OBBT_SNIFF_MAX, min OBBT_SNIFF_MIN, attempt
 * OBBT_SNIFF_ATTEMPT, timeout OBBT_SNIFF_TIMEOUT. With refuse != 0 the maximum interval is written as 0, which the controller answers with Invalid HCI
 * Command Parameters: the link stays active. A request that is already shorter is left alone. Rewrites cmd in place; 1 when it changed. */
#define OBBT_OP_SNIFF_MODE 0x0803u
#define OBBT_SNIFF_MAX 40u /* 25 ms */
#define OBBT_SNIFF_MIN 20u
#define OBBT_SNIFF_ATTEMPT 4u
#define OBBT_SNIFF_TIMEOUT 1u
int obbt_cmd_sniff_short(u8 *cmd, u32 len, const u8 *audio, int refuse);

/* ---- SCO (v1.1.0: the HFP mic/speaker data path for obbtaud; SCO-SPEC.md and DESIGN.md of 2026-11-17-bt-mic) ---------------------------
 * The sco-rx ring (id 9) and sco-tx ring (id 3) carry one HCI SCO packet per in-place element: a 3-byte header
 * (12-bit handle + 2 packet-status bits, u8 payload length) and the payload, no H4 byte, never trusting a length
 * field (3 + N <= the 724-byte footer). The software FIFOs are CPU-only; everything the module reads stays in the
 * common buffer so the bit-32 DMA rule of obbt_fdo.c holds. */
#define OBBT_SCO_PKT_MAX 724u /* the sco ring footer */
#define OBBT_SCO_FIFO_N 8u    /* software packets each direction */
/* HCI air mode values (include/net/bluetooth/hci.h): 0 u-law, 1 A-law, 2 CVSD, 3 transparent */
#define OBBT_SCO_AIR_CVSD 2u
#define OBBT_SCO_AIR_TRANSPARENT 3u
#define OBBT_SCO_AIR_NONE 0xffu /* a parsed 0x2D reports this: the event carries no air mode */
/* an HCI SCO packet: exact length 3 + payload length, within max; 0 otherwise (never trusts the length byte alone) */
int obbt_sco_ok(const u8 *pkt, u32 len, u32 max);
/* the 12-bit connection handle of a validated packet */
OBBT_INLINE u16 obbt_sco_handle(const u8 *pkt) { return (u16)((pkt[0] | pkt[1] << 8) & 0x0fff); }
/* builds a packet at pkt; the total length or 0 when 3 + plen > max */
u32 obbt_sco_build(u8 *pkt, u32 max, u16 handle, u8 flags, const u8 *payload, u8 plen);
/* a parsed Synchronous_Connection_Complete (0x2C, plen 17) or _Changed (0x2D, plen 9); the bd addr of 0x2C is never copied out */
struct obbt_sco_conn { u8 code, status, linkType, airMode; u16 handle, txLen, rxLen; };
int obbt_sco_conn_evt(const u8 *evt, u32 len, struct obbt_sco_conn *c);
/* the passively tracked sync link: a successful 0x2C/0x2D sets handle + negotiated parameters, a Disconnection_Complete of
 * the live handle clears it; the caller still forwards every event to bthport */
struct obbt_sco_state { u16 handle, txLen, rxLen; u8 airMode, active; };
void obbt_sco_reset(struct obbt_sco_state *s);
/* 0 not SCO-relevant, 1 a 0x2C/0x2D (parsed), 2 the live handle's Disconnection_Complete (state cleared); *chg = the state changed */
int obbt_sco_track(struct obbt_sco_state *s, const u8 *evt, u32 len, int *chg);
/* the CPU-only FIFOs: push drops the oldest when full (returns 1), pop into a too-small buffer loses the packet (returns -1);
 * the ring copy path peeks then drops. head/tail are monotonic, the buffer index is mod OBBT_SCO_FIFO_N. */
struct obbt_sco_fifo { u8 pkt[OBBT_SCO_FIFO_N][OBBT_SCO_PKT_MAX]; u16 len[OBBT_SCO_FIFO_N]; u16 head, tail; };
void obbt_sco_fifo_reset(struct obbt_sco_fifo *q);
u16 obbt_sco_fifo_used(const struct obbt_sco_fifo *q);
int obbt_sco_push(struct obbt_sco_fifo *q, const u8 *pkt, u32 len);      /* RX: 0 queued, 1 queued with the oldest dropped, -1 bad length */
int obbt_sco_put(struct obbt_sco_fifo *q, const u8 *pkt, u32 len);       /* TX: 0 queued, -1 full (nothing dropped), -2 bad length */
int obbt_sco_pop(struct obbt_sco_fifo *q, u8 *out, u32 cap, u32 *len);   /* 0 + *len, 1 empty, -1 the packet did not fit (dropped) */
int obbt_sco_peek(const struct obbt_sco_fifo *q, const u8 **pkt, u32 *len);
void obbt_sco_drop(struct obbt_sco_fifo *q);
/* the private direct-interface query (IOCTL_OBBT_SCO_QUERY_INTERFACE, obbtscoif.h): a kernel caller only, no input,
 * exactly the interface struct as output: user mode never receives kernel pointers */
int obbt_sco_query_ok(int kernelMode, u32 inSize, u32 outSize, u32 ifSize);
/* codec 1 (8-kHz CVSD) needs air mode 2, codec 2 (16-kHz mSBC over transparent) needs air mode 3; OBBT_SCO_AIR_NONE never matches */
int obbt_sco_codec_ok(u32 codecId, u8 airMode);

/* ---- _DSD (IOCTL_ACPI_EVAL_METHOD output, WDK shared/acpiioct.h) -------------------------------------------------------------------- */
/* ACPI_EVAL_OUTPUT_BUFFER: u32 'BoeA' signature, u32 Length, u32 Count, then ACPI_METHOD_ARGUMENTs {u16 Type, u16 DataLength, data},
 * each next one at +4 + max(4, DataLength); a Package's data is its nested arguments. Finds the String argument `name` anywhere in the
 * tree and returns the Integer right after it in the same package: 0 and *val, *width (DataLength 4 or 8), or -1. */
#define OBBT_ACPI_OUT_SIG 0x426f6541u    /* 'BoeA', V1: argument header 4 bytes */
#define OBBT_ACPI_OUT_SIG_V2 0x4b6f6541u /* 'KoeA', V2: argument header 8 bytes (u16 Type, pad, u32 DataLength) */
int obbt_dsd_int(const void *buf, u32 size, const char *name, u64 *val, u32 *width);

#endif
