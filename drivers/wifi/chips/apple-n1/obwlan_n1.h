/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: 2026 Sasha Kot */
/* obwlan, Apple N1 (PCI 106b:1902): the ACIPC 0x300 transport and the "ACI" command protocol as WIFI-PROTOCOL-SPEC.md (2026-11-16) describes them:
 * registers, the context block, messages, ring elements, commands and events. No MMIO, no allocation, no globals. */
#ifndef OBWLAN_N1_H
#define OBWLAN_N1_H

#include "obwlan_core.h"

/* ---- BAR0 (spec 1.1) ---- */
#define OBW_R_EXEC_STAGE 0x0008u
#define OBW_R_IPC_STATUS 0x000cu
#define OBW_R_CTX_LO 0x0010u
#define OBW_R_CTX_HI 0x0014u
#define OBW_R_WIN_LO 0x0018u
#define OBW_R_WIN_HI 0x001cu
#define OBW_R_WIN_SIZE 0x0020u
#define OBW_R_DB_CONTROL 0x1004u
#define OBW_R_IPC_CONTROL 0x1028u
#define OBW_EXEC_OS 2u

/* ---- the driver's one buffer (spec 1.2 for the first 0x920 bytes; the rest is this driver's choice) ---- */
#define OBW_NCR 234u
#define OBW_NTR 192u
#define OBW_PERIPH 0x068u
#define OBW_IDX_CR_HEAD 0x078u /* module writes */
#define OBW_IDX_TR_TAIL 0x24cu /* module writes */
#define OBW_IDX_CR_TAIL 0x3ccu /* host writes */
#define OBW_IDX_TR_HEAD 0x5a0u /* host writes */
#define OBW_MCR 0x720u         /* 16 x 16 */
#define OBW_MTR 0x820u         /* 16 x 16 */
#define OBW_MSG_N 16u
#define OBW_MSG 0x1000u /* 16 x 0x80 message slots */
#define OBW_MSG_SZ 0x80u
#define OBW_RING_N 32u       /* elements of every control ring (plist bound 16..1024) */
#define OBW_RINGS 0x2000u    /* CR 1..4 then TR 1..4, 0x200 each */
#define OBW_CMD_BUF 0x4000u  /* 4 x 0x800 request buffers */
#define OBW_CMD_SZ 0x800u
#define OBW_RSP_BUF 0x6000u  /* 31 x 0x1000 */
#define OBW_EVT_BUF 0x25000u /* 31 x 0x1000 */
#define OBW_MGT_BUF 0x44000u /* 31 x 0xa00 */
#define OBW_RSP_SZ 0x1000u
#define OBW_EVT_SZ 0x1000u
#define OBW_MGT_SZ 0xa00u
#define OBW_SCRATCH 0x100000u
#define OBW_SCRATCH_SZ 0x500000u
/* stage 3, the data rings (spec 1.8, 1.9, 3): element counts are this driver's choice inside the plist bounds (128..2048, completion rings up to 8192) */
#define OBW_DRX_N 2048u /* data-rx: TR 12 (16-byte elements, out of order: the tag is the buffer) and CR 15 (32-byte elements). With 1024 the completion ring was seen
                         * 1020 deep (run wifi6-a4): the chip had no buffer left. The driver falls back to 1024 when the chip refuses 2048 */
#define OBW_DTX_N 1024u /* each data-tx transfer ring (32-byte elements: descriptor + 16-byte footer) */
#define OBW_DTX_RINGS 5u /* the group ring, then one unicast ring per access category */
#define OBW_DTX_CRN 1024u
#define OBW_DTX_BUFS 2048u
#define OBW_DATA_SZ 2048u
#define OBW_DRX_CR 0x600000u                              /* 2048 x 32 */
#define OBW_DRX_TR 0x610000u                              /* 2048 x 16 */
#define OBW_DTX_CR 0x618000u                              /* 1024 x 32 */
#define OBW_DRX_BUF 0x620000u                             /* 2048 x 2048 */
#define OBW_DTX_BUF 0xa20000u                             /* 2048 x 2048 */
#define OBW_DTX_TR 0xe20000u                              /* 5 rings x 1024 x 32 */
/* ---- the transport outside a device instance (a device restart without a reboot) ----
 * The firmware has no way back from ipc_status 2: macOS writes ipc_control 1 and 2 and nothing else (AirshipDK update_ipc_control_register 0x246e04 has those
 * two callers), its teardown of the main stage is host-side only and is always followed by a function reset, and the Wi-Fi firmware asserts when a control ring
 * of service 4..6 is closed (aciw htm_verify_service_closure 0x1199d0). So a device instance that goes away leaves the transport running and parks it: the
 * link is left, the data-tx rings are closed, and what the host knows about every other ring is written here, at the end of the buffer the firmware keeps
 * using. The next instance finds the buffer (the driver keeps its address in a volatile registry key), checks the record against the index arrays and goes on
 * where the last one stopped. */
#define OBW_KEEP 0xe48000u
#define OBW_KEEP_SZ 0x8000u
#define OBW_KEEP_MAGIC 0x4b57424fu /* "OBWK" */
#define OBW_KEEP_VER 1u            /* changes with this record or with the layout of the buffer */
#define OBW_TOTAL (OBW_KEEP + OBW_KEEP_SZ)
enum { OBW_KEEP_IDLE = 0,   /* the buffer was never given to the firmware, or is being set up */
       OBW_KEEP_LIVE = 1,   /* a device instance runs the transport (or went away without parking it) */
       OBW_KEEP_PARKED = 2 }; /* no instance: the record below is the transport's state */
struct obw_keep_rx { /* a module-to-host control ring */
    u16 head, crTail;
    u8 bufOf[OBW_RING_N];
};
struct obw_keep {
    u32 magic, ver, total, state;
    u64 va, pa, dev; /* the buffer: kernel address, physical address, device address */
    u16 mtrHead, mcrTail, rqHead, rqCrTail, seq;
    u16 dataOk, drxN, drxHead, drxCrTail, dtxCrTail; /* dataOk: data-rx TR 12 / CR 15 and data-tx CR 76 are open */
    u32 rxFreeN, parks;
    struct obw_keep_rx rx[3]; /* cmd-response, events, management */
    u16 rxFree[OBW_DRX_N];
    u8 rxPosted[OBW_DRX_N];
};
/* in the room behind struct obw_keep, where no other build looks: the tag of the wanted network's name for the next device instance (obwlan_sup.h, obw_net_tag). In the buffer and
 * not in the registry, because a name can be tried against its hash. {magic, tag} */
#define OBW_KEEP_WANT (OBW_KEEP + 0x7f00u)
#define OBW_KEEP_WANT_MAGIC 0x5457424fu /* "OBWT" */
#define OBW_ID_DRX_TR 12u
#define OBW_ID_DRX_CR 15u
#define OBW_SLOT_DRX_CR 207u
#define OBW_ID_DTX_CR 76u
#define OBW_SLOT_DTX_CR 192u
#define OBW_ID_DTX_EAPOL 24u /* the eapol ring: peer 00:00:00:00:00:00, AC 3 (opened only as an experiment: Tune 0x400000) */
#define OBW_ID_DTX_MC 25u /* group-addressed frames: peer ff:ff:ff:ff:ff:ff, AC 3 */
#define OBW_ID_DTX_UC 26u /* unicast frames: peer = the BSSID; ring 26 + AC for the access categories 0 BE, 1 BK, 2 VI, 3 VO (spec 3.2) */
#define OBW_R_DB_TX 0x1030u
#define OBW_R_DB_RX 0x1050u

/* ring ids = index slots: 1 cmd-request, 2 cmd-response, 3 events, 4 management (transfer and completion ring alike) */
enum { OBW_RQ = 1, OBW_RS = 2, OBW_EV = 3, OBW_MG = 4 };
OBW_INLINE u32 obw_cr_off(u32 id) { return OBW_RINGS + (id - 1u) * 0x200u; }
OBW_INLINE u32 obw_tr_off(u32 id) { return OBW_RINGS + (3u + id) * 0x200u; }

/* Why a parked transport cannot be taken over (0: it can). buf is the buffer the record lies in. The indices the host writes must be the record's, the ones the
 * module writes must be inside their rings, and every data-rx buffer is either free or with the module. */
OBW_INLINE u32 obw_keep_idx(const u8 *buf, u32 array, u32 slot) { return obw_g16(buf + array + 2u * slot); }
OBW_INLINE u32 obw_keep_check(const struct obw_keep *k, const u8 *buf)
{
    u32 i, j, posted = 0;

    if (k->magic != OBW_KEEP_MAGIC || k->ver != OBW_KEEP_VER || k->total != OBW_TOTAL)
        return 1;
    if (k->state != OBW_KEEP_PARKED)
        return 2;
    if (k->mtrHead >= OBW_MSG_N || k->mcrTail >= OBW_MSG_N || obw_keep_idx(buf, OBW_IDX_TR_HEAD, 0) != k->mtrHead || obw_keep_idx(buf, OBW_IDX_CR_TAIL, 0) != k->mcrTail ||
        obw_keep_idx(buf, OBW_IDX_TR_TAIL, 0) >= OBW_MSG_N || obw_keep_idx(buf, OBW_IDX_CR_HEAD, 0) >= OBW_MSG_N)
        return 3;
    if (k->rqHead >= OBW_RING_N || k->rqCrTail >= OBW_RING_N || obw_keep_idx(buf, OBW_IDX_TR_HEAD, 1) != k->rqHead || obw_keep_idx(buf, OBW_IDX_CR_TAIL, 1) != k->rqCrTail ||
        obw_keep_idx(buf, OBW_IDX_TR_TAIL, 1) >= OBW_RING_N || obw_keep_idx(buf, OBW_IDX_CR_HEAD, 1) >= OBW_RING_N)
        return 4;
    for (i = 0; i < 3; i++) {
        const struct obw_keep_rx *r = &k->rx[i];
        u32 id = 2u + i;

        if (r->head >= OBW_RING_N || r->crTail >= OBW_RING_N || obw_keep_idx(buf, OBW_IDX_TR_HEAD, id) != r->head || obw_keep_idx(buf, OBW_IDX_CR_TAIL, id) != r->crTail ||
            obw_keep_idx(buf, OBW_IDX_TR_TAIL, id) >= OBW_RING_N || obw_keep_idx(buf, OBW_IDX_CR_HEAD, id) >= OBW_RING_N)
            return 5;
        for (j = 0; j < OBW_RING_N; j++)
            if (r->bufOf[j] >= OBW_RING_N - 1u)
                return 5;
    }
    if (!k->dataOk)
        return 0;
    if ((k->drxN != OBW_DRX_N && k->drxN != 1024u) || k->drxHead >= k->drxN || k->drxCrTail >= k->drxN || k->dtxCrTail >= OBW_DTX_CRN || k->rxFreeN > k->drxN ||
        obw_keep_idx(buf, OBW_IDX_TR_HEAD, OBW_ID_DRX_TR) != k->drxHead || obw_keep_idx(buf, OBW_IDX_CR_TAIL, OBW_SLOT_DRX_CR) != k->drxCrTail ||
        obw_keep_idx(buf, OBW_IDX_TR_TAIL, OBW_ID_DRX_TR) >= k->drxN || obw_keep_idx(buf, OBW_IDX_CR_HEAD, OBW_SLOT_DRX_CR) >= k->drxN ||
        obw_keep_idx(buf, OBW_IDX_CR_TAIL, OBW_SLOT_DTX_CR) != k->dtxCrTail || obw_keep_idx(buf, OBW_IDX_CR_HEAD, OBW_SLOT_DTX_CR) >= OBW_DTX_CRN)
        return 6;
    for (i = 0; i < k->drxN; i++)
        posted += k->rxPosted[i] != 0;
    for (i = 0; i < k->rxFreeN; i++)
        if (k->rxFree[i] >= k->drxN || k->rxPosted[k->rxFree[i]])
            return 7;
    return posted + k->rxFreeN == k->drxN ? 0 : 7;
}

/* what a start does with the function as it finds it: a fresh function gets the main-stage start, a running one is taken over when its record allows it, and
 * anything else needs the function reset */
enum { OBW_START_COLD, OBW_START_WARM, OBW_START_NONE };
OBW_INLINE u32 obw_start_mode(u32 exec_stage, u32 ipc_status, u32 keep_check)
{
    if (exec_stage != OBW_EXEC_OS)
        return OBW_START_NONE;
    if (ipc_status == 0)
        return OBW_START_COLD;
    return ipc_status == 2 && keep_check == 0 ? OBW_START_WARM : OBW_START_NONE;
}

/* the 0x68-byte context info (spec 1.2); dev = device address of the buffer */
OBW_INLINE void obw_ctx(u8 *c, u64 dev)
{
    memset(c, 0, 0x68);
    obw_p16(c + 0x00, 0x0300);
    obw_p16(c + 0x02, 0x0068);
    obw_p64(c + 0x08, dev + OBW_PERIPH);
    obw_p64(c + 0x10, dev + OBW_IDX_CR_HEAD);
    obw_p64(c + 0x18, dev + OBW_IDX_TR_TAIL);
    obw_p64(c + 0x20, dev + OBW_IDX_CR_TAIL);
    obw_p64(c + 0x28, dev + OBW_IDX_TR_HEAD);
    obw_p16(c + 0x30, OBW_NCR);
    obw_p16(c + 0x32, OBW_NTR);
    obw_p64(c + 0x34, dev + OBW_MCR);
    obw_p64(c + 0x3c, dev + OBW_MTR);
    obw_p16(c + 0x44, OBW_MSG_N);
    obw_p16(c + 0x46, OBW_MSG_N);
    obw_p16(c + 0x48, 0);      /* MTR doorbell selector: ringdb-control */
    obw_p16(c + 0x4a, 0xffff); /* MCR: none */
    obw_p64(c + 0x58, dev + OBW_SCRATCH);
    obw_p32(c + 0x60, OBW_SCRATCH_SZ);
}

/* completion-ring open, 0x2c bytes (spec 1.4): a control ring, no group, no doorbell, MSI vector 2 */
#define OBW_CR_OPEN_LEN 0x2cu
OBW_INLINE void obw_cr_open(u8 *m, u32 id, u64 ring_dev, u32 n)
{
    memset(m, 0, OBW_CR_OPEN_LEN);
    m[0] = 2;
    obw_p16(m + 0x04, id);
    obw_p16(m + 0x06, id);
    obw_p64(m + 0x08, ring_dev);
    obw_p16(m + 0x10, n);
    obw_p16(m + 0x12, 0xffff);
    obw_p16(m + 0x14, 0xffff);
    obw_p16(m + 0x1c, 2);
}

/* transfer-ring open, 0x34 bytes: a control ring on completion ring `id`, doorbell selector 0, MSI vector 2 */
#define OBW_TR_OPEN_LEN 0x34u
OBW_INLINE void obw_tr_open(u8 *m, u32 id, u64 ring_dev, u32 n)
{
    memset(m, 0, OBW_TR_OPEN_LEN);
    m[0] = 1;
    obw_p16(m + 0x04, id);
    obw_p16(m + 0x06, id);
    obw_p64(m + 0x08, ring_dev);
    obw_p64(m + 0x10, ~0ull);
    obw_p16(m + 0x18, n);
    obw_p16(m + 0x1a, id);
    obw_p16(m + 0x1c, 0);
    obw_p16(m + 0x24, 2);
}

/* a 16-byte transfer descriptor with an out-of-line buffer (spec 1.5) */
OBW_INLINE void obw_td(u8 *e, u32 len, u64 addr, u16 tag)
{
    e[0] = 1;
    e[1] = (u8)len;
    e[2] = (u8)(len >> 8);
    e[3] = (u8)(len >> 16);
    obw_p64(e + 4, addr);
    obw_p16(e + 12, tag);
    e[14] = 0;
    e[15] = 0;
}

struct obw_cd { u8 flags, status; u16 ring, tag; u32 len; u32 word; };
OBW_INLINE void obw_cd(const u8 *e, struct obw_cd *c)
{
    c->flags = e[0];
    c->status = e[1];
    c->ring = (u16)obw_g16(e + 2);
    c->tag = (u16)obw_g16(e + 4);
    c->len = e[6] | (u32)e[7] << 8 | (u32)e[8] << 16;
    c->word = obw_g32(e + 12);
}
/* status code (bits 3:1): 1, 2, 3 = completed */
OBW_INLINE int obw_cd_ok(const struct obw_cd *c) { u32 k = (c->status >> 1) & 7u; return k >= 1 && k <= 3; }

/* ---- ACI (spec 2.1) ---- */
#define OBW_ACI_HDR 0x18u
#define OBW_ACI_RSP 0x41u
#define OBW_ACI_EVT 0x43u
#define OBW_ACI_MGT 0x71u
/* a request: the header (type 0, interface 0) and `blen` body bytes; returns the size, 0 when it does not fit a request buffer */
OBW_INLINE u32 obw_aci_req(u8 *m, u32 cmd, u16 seq, const u8 *body, u32 blen)
{
    if (blen > OBW_CMD_SZ - OBW_ACI_HDR)
        return 0;
    memset(m, 0, OBW_ACI_HDR);
    obw_p16(m + 0x10, OBW_ACI_HDR + blen);
    obw_p16(m + 0x12, seq);
    obw_p32(m + 0x14, cmd);
    if (blen)
        memcpy(m + OBW_ACI_HDR, body, blen);
    return OBW_ACI_HDR + blen;
}

/* the body of AciStartScanNew 0x1000f (spec 2.6) for `n` channels {number, band}: passive (flags 0x12) or active wildcard (0x10); returns its length */
OBW_INLINE u32 obw_scan_body(u8 *b, u8 handle, int passive, const u8 (*ch)[2], u32 n)
{
    u32 i, o;

    memset(b, 0, 0x0e);
    b[0] = handle & 0x1f;
    b[3] = 0x80;
    b[7] = passive ? 0x12 : 0x10;
    obw_p16(b + 8, 40);
    obw_p16(b + 10, 40);
    obw_p16(b + 12, 110);
    o = 0x0e;
    obw_p16(b + o, 0x0104);
    obw_p16(b + o + 2, 1 + 4 * n);
    b[o + 4] = (u8)n;
    for (i = 0; i < n; i++) {
        b[o + 5 + 4 * i] = ch[i][0];
        b[o + 6 + 4 * i] = (u8)(ch[i][1] == 2 ? 0x12 : ch[i][1]);
        b[o + 7 + 4 * i] = 0;
        b[o + 8 + 4 * i] = 0;
    }
    o += 5 + 4 * n;
    obw_p16(b + o, 0x0165);
    obw_p16(b + o + 2, 5);
    memset(b + o + 4, 0, 5);
    b[o + 6] = 1;
    return o + 9;
}

/* a management message (type 0x71: header, radiotap, 802.11 frame): the frame and its length, or 0 when the message is malformed. *rt = the radiotap header. */
OBW_INLINE u32 obw_mgmt_frame(const u8 *m, u32 len, const u8 **frame, const u8 **rt, u32 *rtlen)
{
    u32 size, o, rl;

    if (len < OBW_ACI_HDR + 8 || m[0] != OBW_ACI_MGT)
        return 0;
    size = obw_g16(m + 0x10);
    o = m[1] ? m[1] : OBW_ACI_HDR;
    if (size > len || o + 4 > size)
        return 0;
    rl = obw_g16(m + o + 2);
    if (rl < 8 || o + rl + 24 > size)
        return 0;
    *rt = m + o;
    *rtlen = rl;
    *frame = m + o + rl;
    return size - o - rl;
}

#define OBW_EVT_SCAN_COMPLETE 0x05u
#define OBW_EVT_SCAN_CHANNEL 0x30u

/* AciGetHwSupportedChannels response (run wifi1-c1): u8 count at 0x18, then 4-byte AciChannel entries. The 20 MHz ones (width byte 0) go to out[] as
 * {number, band 0/1/2}; returns how many. */
OBW_INLINE u32 obw_hw_channels(const u8 *rsp, u32 len, u8 (*out)[2], u32 cap)
{
    u32 n, i, k = 0;

    if (len < OBW_ACI_HDR + 1)
        return 0;
    n = rsp[OBW_ACI_HDR];
    for (i = 0; i < n && OBW_ACI_HDR + 1 + 4 * i + 4 <= len && k < cap; i++) {
        const u8 *e = rsp + OBW_ACI_HDR + 1 + 4 * i;

        if (e[2] == 0 && e[0] != 0 && ((e[1] & 3u) != 2 || (e[0] & 15u) == 5)) {
            out[k][0] = e[0];
            out[k][1] = e[1] & 3u;
            k++;
        }
    }
    return k;
}

/* ---- stage 3: connection and data path (pure) ---- */
#define OBW_EVT_CONNECT_COMPLETE 0x00u
#define OBW_EVT_ASSOCIATED 0x01u
#define OBW_EVT_BSSID_CHANGED 0x02u
#define OBW_EVT_CONNECTION_LOSS 0x03u
#define OBW_EVT_DISCONN_COMPLETE 0x04u
#define OBW_EVT_BMM 0x4du /* beacon-miss management */
#define OBW_EVT_4WAY 0x50u

/* a data ring's open messages (spec 1.4, 1.8): `client` = the 10 bytes of client data {0, hardware interface, TID, AC, peer[6]}. Return the length. */
OBW_INLINE u32 obw_data_cr_open(u8 *m, u32 id, u32 slot, u64 ring_dev, u32 n, u32 group, u32 db, u32 vec, const u8 *client)
{
    memset(m, 0, 0x36);
    m[0] = 2;
    m[2] = 4; /* 16-byte completion footer */
    obw_p16(m + 0x04, id);
    obw_p16(m + 0x06, slot);
    obw_p64(m + 0x08, ring_dev);
    obw_p16(m + 0x10, n);
    obw_p16(m + 0x12, group);
    obw_p16(m + 0x14, db);
    obw_p16(m + 0x1c, vec);
    memcpy(m + 0x2c, client, 10);
    return 0x36;
}
/* cr = the completion ring, or the completion group when flags bit 9 is set; footer = 4 for a data-tx ring (16 bytes), 0 for data-rx */
OBW_INLINE u32 obw_data_tr_open(u8 *m, u32 id, u32 slot, u64 ring_dev, u32 n, u32 cr, u32 db, u32 flags, u32 vec, u32 footer, const u8 *client)
{
    memset(m, 0, 0x3e);
    m[0] = 1;
    m[2] = (u8)footer;
    obw_p16(m + 0x04, id);
    obw_p16(m + 0x06, slot);
    obw_p64(m + 0x08, ring_dev);
    obw_p64(m + 0x10, ~0ull);
    obw_p16(m + 0x18, n);
    obw_p16(m + 0x1a, cr);
    obw_p16(m + 0x1c, db);
    obw_p16(m + 0x1e, flags);
    obw_p16(m + 0x24, vec);
    memcpy(m + 0x34, client, 10);
    return 0x3e;
}
/* close: type 3 = transfer ring, 4 = completion ring */
OBW_INLINE u32 obw_ring_close(u8 *m, u32 type, u32 id)
{
    m[0] = (u8)type;
    m[1] = 0;
    obw_p16(m + 2, id);
    return 4;
}

/* byte 2 of an AciChannel (spec 2.2) for that channel: 0 = 20 MHz; 1, 2 = 40 (primary = center +2, -2); 3..6 = 80 (+6 .. -6); 7..14 = 160 (+14 .. -14);
 * 15..30 = 320 (+30 .. -30) [the last is inferred: macOS's table ends at 160, and the firmware of 27.0.1 aborts on such an entry in AciConnect: never send it]. */
OBW_INLINE u32 obw_aci_width(u32 primary, u32 center, u32 width)
{
    u32 half = width / 10 - 2, base = width == 40 ? 1u : width == 80 ? 3u : width == 160 ? 7u : 15u; /* half: the primary's largest distance from the center */

    if (width <= 20)
        return 0;
    return base + (center + half - primary) / 4;
}
/* the width in MHz an AciChannel's byte 2 stands for */
OBW_INLINE u32 obw_aci_mhz(u32 code) { return code == 0 ? 20u : code <= 2 ? 40u : code <= 6 ? 80u : code <= 14 ? 160u : 320u; }

/* the body of AciConnect 0x20000 (spec 2.7) for one candidate. akm 0 = an open network (no key, no RSN element); akm 8 = SAE: no PMK, the passphrase in TLV
 * 0x0139 and authentication algorithm 3. Returns the length. b needs 0x82 + 0x60 + ssid + rsn + passphrase bytes. */
OBW_INLINE u32 obw_connect_body(u8 *b, const u8 *bssid, u32 chan, u32 band, u32 akm, const u8 *pmk, const u8 *ssid, u32 ssid_len, const u8 *rsn, u32 rsn_len,
                                const u8 *pass, u32 pass_len)
{
    static const u32 times[5] = {1000, 6000, 6000, 60000, 300};
    u32 o = 0x82, i;
    u8 *p;

    memset(b, 0, 0x82);
    b[0] = 1;
    memcpy(b + 1, bssid, 6);
    b[7] = (u8)chan;
    b[8] = (u8)band;
    if (akm == 8) {
        b[0x46] = 3;
        b[0x47] = 8;
        obw_p16(b + 0x48, 4);
    } else if (akm) {
        b[0x47] = (u8)akm;
        obw_p16(b + 0x48, 4);
        obw_p16(b + 0x4a, 32);
        memcpy(b + 0x4c, pmk, 32);
    }
    obw_p16(b + 0x80, 45000);
    p = obw_tlv(b + o, 0x0130, 1);
    p[0] = 0;
    o += 5;
    p = obw_tlv(b + o, 0xf913, 0x14);
    for (i = 0; i < 5; i++)
        obw_p32(p + 4 * i, times[i]);
    o += 0x18;
    p = obw_tlv(b + o, 0x0156, ssid_len + 3);
    p[0] = 1;
    p[1] = 0;
    p[2] = (u8)ssid_len;
    memcpy(p + 3, ssid, ssid_len);
    o += 7 + ssid_len;
    if (akm) {
        p = obw_tlv(b + o, 0x30, rsn_len);
        memcpy(p, rsn, rsn_len);
        o += 4 + rsn_len;
        if (akm == 8) {
            p = obw_tlv(b + o, 0x0139, pass_len + 2);
            obw_p16(p, pass_len);
            memcpy(p + 2, pass, pass_len);
            o += 6 + pass_len;
        }
        p = obw_tlv(b + o, 0x013c, 1);
        p[0] = 0;
        o += 5;
    }
    /* the MLD configuration. aciw 27.0.1 (0x572810) refuses a 0x0178 shorter than 13 bytes with status 347 and copies 14 (run wifi3-b1: macOS 26.5.1's 12
     * bytes were refused); byte 13 is a flag byte it reads only when bit 0 is set. The value is macOS 27.0.1's default
     * (ACIConnectionAdapter::initMldGlobalConfiguration 0x9c4bac): byte 11 = 3, which 0.3.7 sent as 0. It is the last TLV: the driver may replace its value. */
    p = obw_tlv(b + o, 0x0178, 14);
    p[0] = 1;
    p[1] = 0;
    p[2] = 1;
    memset(p + 3, 0xff, 8);
    p[11] = 3;
    p[12] = p[13] = 0;
    return o + 18;
}

/* AciDisconnect 0x20001 body (spec 2.7): the 802.11 reason, then TLV 0x0148 */
OBW_INLINE u32 obw_disconnect_body(u8 *b, u32 reason)
{
    memset(b, 0, 0x10);
    obw_p16(b, reason);
    obw_p16(b + 8, 0x0148);
    obw_p16(b + 10, 4);
    return 0x10;
}

#endif
