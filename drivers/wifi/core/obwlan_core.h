/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: 2026 Sasha Kot */
/* obwlan core: the pure part of the driver that no chip owns: integer types and byte order, 802.11 frames and elements, WDI TLVs, the choice of an
 * access point. No MMIO, no allocation, no globals. What only one chip has is in chips/. */
#ifndef OBWLAN_CORE_H
#define OBWLAN_CORE_H

#if defined(OBWLAN_KERNEL)
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
#else
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
#endif
#include <string.h>
#if defined(_MSC_VER)
#define OBW_INLINE static __inline
#else
#define OBW_INLINE static inline
#endif

OBW_INLINE void obw_p16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
OBW_INLINE void obw_p32(u8 *p, u32 v) { obw_p16(p, v); obw_p16(p + 2, v >> 16); }
OBW_INLINE void obw_p64(u8 *p, u64 v) { obw_p32(p, (u32)v); obw_p32(p + 4, (u32)(v >> 32)); }
OBW_INLINE u32 obw_g16(const u8 *p) { return p[0] | (u32)p[1] << 8; }
OBW_INLINE u32 obw_g32(const u8 *p) { return obw_g16(p) | obw_g16(p + 2) << 16; }
OBW_INLINE u16 obw_next(u16 i, u16 n) { return (u16)(i + 1u == n ? 0u : i + 1u); }

/* the SSID element of a beacon / probe response (elements from frame + 0x24): its length and bytes, -1 when absent */
OBW_INLINE int obw_ssid(const u8 *frame, u32 flen, const u8 **ssid)
{
    u32 o = 0x24;

    while (o + 2 <= flen && o + 2 + frame[o + 1] <= flen) {
        if (frame[o] == 0) {
            *ssid = frame + o + 2;
            return frame[o + 1];
        }
        o += 2 + frame[o + 1];
    }
    return -1;
}

/* ---- stage 2: what the WiFiCx layer needs (pure) ---- */
#define OBW_CH_MAX 59u /* channels of one AciStartScanNew (spec 2.6) */

/* centre frequency in MHz of a 20 MHz channel; band 0 = 2.4 GHz, 1 = 5 GHz, 2 = 6 GHz */
OBW_INLINE u32 obw_chan_freq(u32 chan, u32 band)
{
    if (band == 0)
        return chan == 14 ? 2484u : 2407u + 5u * chan;
    return (band == 1 ? 5000u : 5950u) + 5u * chan;
}

/* the reverse; 0 when the frequency is in no band */
OBW_INLINE int obw_freq_chan(u32 f, u32 *chan, u32 *band)
{
    if (f == 2484) {
        *chan = 14;
        *band = 0;
    } else if (f >= 2412 && f <= 2472) {
        *chan = (f - 2407) / 5;
        *band = 0;
    } else if (f >= 5955 && f <= 7115) {
        *chan = (f - 5950) / 5;
        *band = 2;
    } else if (f >= 5035 && f <= 5895) {
        *chan = (f - 5000) / 5;
        *band = 1;
    } else
        return 0;
    return 1;
}

/* a radiotap header: the channel frequency (field 3) and the antenna signal in dBm (field 5), walking the fields 0..5 of the first present word with their
 * alignment. Returns bit 0 = frequency found, bit 1 = signal found. */
OBW_INLINE u32 obw_radiotap(const u8 *rt, u32 len, u32 *freq, int *dbm)
{
    static const u8 size[6] = {8, 1, 1, 4, 2, 1}, align[6] = {8, 1, 1, 2, 2, 1};
    u32 present, o = 4, bit, got = 0;

    if (len < 8 || obw_g16(rt + 2) > len)
        return 0;
    len = obw_g16(rt + 2);
    do { /* skip the present words */
        if (o + 4 > len)
            return 0;
        o += 4;
    } while (rt[o - 1] & 0x80);
    present = obw_g32(rt + 4);
    for (bit = 0; bit < 6; bit++) {
        if (!(present >> bit & 1))
            continue;
        o = (o + align[bit] - 1u) & ~(u32)(align[bit] - 1u);
        if (o + size[bit] > len)
            return got;
        if (bit == 3) {
            *freq = obw_g16(rt + o);
            got |= 1;
        } else if (bit == 5) {
            *dbm = (int)(signed char)rt[o];
            got |= 2;
        }
        o += size[bit];
    }
    return got;
}

/* Windows' link quality 0..100 from dBm (the usual linear map: -100 dBm = 0, -50 dBm = 100) */
OBW_INLINE u32 obw_quality(int dbm) { return dbm <= -100 ? 0u : dbm >= -50 ? 100u : (u32)(2 * (dbm + 100)); }

/* WDI TLVs: {u16 type, u16 length, value}, no padding */
#define OBW_WDI_HDR 16u
#define OBW_TLV_BSSID 0x02u
#define OBW_TLV_BSS_ENTRY 0x08u
#define OBW_TLV_PROBE_RSP 0x09u
#define OBW_TLV_BEACON 0x0au
#define OBW_TLV_SIGNAL 0x0bu
#define OBW_TLV_BAND_CHANNEL 0x2cu
#define OBW_TLV_BANDID 0x39u
#define OBW_TLV_CHANNEL_INFO 0x3au
#define OBW_TLV_CHANNEL_LIST 0x41u
#define OBW_TLV_RADIO_PARAMS 0xa0u
#define OBW_TLV_RADIO_STATE 0xa1u
#define OBW_WDI_BAND_2400 1u
#define OBW_WDI_BAND_5000 2u
#define OBW_WDI_BAND_6000 5u
OBW_INLINE u32 obw_wdi_band(u32 band) { return band == 0 ? OBW_WDI_BAND_2400 : band == 1 ? OBW_WDI_BAND_5000 : OBW_WDI_BAND_6000; }
OBW_INLINE u8 *obw_tlv(u8 *p, u32 type, u32 len)
{
    obw_p16(p, type);
    obw_p16(p + 2, len);
    return p + 4;
}
/* the next TLV of [*o, len): type and value, 0 at the end or on a broken length */
OBW_INLINE int obw_tlv_next(const u8 *t, u32 len, u32 *o, u32 *type, const u8 **val, u32 *vlen)
{
    if (*o + 4 > len || *o + 4 + obw_g16(t + *o + 2) > len)
        return 0;
    *type = obw_g16(t + *o);
    *vlen = obw_g16(t + *o + 2);
    *val = t + *o + 4;
    *o += 4 + *vlen;
    return 1;
}

/* WDI_TLV_BSS_ENTRY for one received beacon / probe response (an 802.11 management frame `fr` of `fl` bytes): BSSID, the frame body from the time stamp on,
 * signal, channel. Returns the TLV's total length, 0 when it does not fit `cap` or a 16-bit length. */
OBW_INLINE u32 obw_bss_entry(u8 *out, u32 cap, const u8 *fr, u32 fl, int dbm, u32 chan, u32 band)
{
    u32 body = fl - 24u, inner = (4 + 6) + (4 + body) + (4 + 8) + (4 + 8);
    u8 *p;

    if (fl < 36 || inner > 0xffffu || 4 + inner > cap)
        return 0;
    p = obw_tlv(out, OBW_TLV_BSS_ENTRY, inner);
    p = obw_tlv(p, OBW_TLV_BSSID, 6);
    memcpy(p, fr + 0x10, 6);
    p = obw_tlv(p + 6, (fr[0] & 0xfc) == 0x50 ? OBW_TLV_PROBE_RSP : OBW_TLV_BEACON, body);
    memcpy(p, fr + 24, body);
    p = obw_tlv(p + body, OBW_TLV_SIGNAL, 8);
    obw_p32(p, (u32)dbm);
    obw_p32(p + 4, obw_quality(dbm));
    p = obw_tlv(p + 8, OBW_TLV_CHANNEL_INFO, 8);
    obw_p32(p, chan);
    obw_p32(p + 4, obw_wdi_band(band));
    return 4 + inner;
}

/* the channels a WDI_TASK_SCAN names (WDI_TLV_BAND_CHANNEL = {WDI_TLV_BANDID u32, WDI_TLV_CHANNEL_INFO_LIST u32[]}, repeated) that are also in the hardware
 * list hw[nhw]; none named = the whole hardware list. Returns the count (at most OBW_CH_MAX). */
OBW_INLINE u32 obw_scan_channels(const u8 *t, u32 len, const u8 (*hw)[2], u32 nhw, u8 (*out)[2])
{
    u32 o = 0, type, vl, n = 0, named = 0, i, j;
    const u8 *v;

    while (obw_tlv_next(t, len, &o, &type, &v, &vl)) {
        u32 io = 0, it, il, band = 0xff;
        const u8 *iv, *list = 0;
        u32 ll = 0;

        if (type != OBW_TLV_BAND_CHANNEL)
            continue;
        while (obw_tlv_next(v, vl, &io, &it, &iv, &il)) {
            if (it == OBW_TLV_BANDID && il >= 4)
                band = obw_g32(iv) == OBW_WDI_BAND_2400 ? 0u : obw_g32(iv) == OBW_WDI_BAND_5000 ? 1u : obw_g32(iv) == OBW_WDI_BAND_6000 ? 2u : 0xffu;
            else if (it == OBW_TLV_CHANNEL_LIST) {
                list = iv;
                ll = il / 4;
            }
        }
        for (i = 0; i < ll; i++) {
            named++;
            for (j = 0; j < nhw && n < OBW_CH_MAX; j++)
                if (hw[j][0] == obw_g32(list + 4 * i) && hw[j][1] == band) {
                    out[n][0] = hw[j][0];
                    out[n][1] = hw[j][1];
                    n++;
                    break;
                }
        }
    }
    if (!named)
        for (j = 0; j < nhw && n < OBW_CH_MAX; j++) {
            out[n][0] = hw[j][0];
            out[n][1] = hw[j][1];
            n++;
        }
    return n;
}

/* ---- the preferred band (the "Preferred Band" advanced property; the values are Intel's RoamingPreferredBandType) ----
 * Windows ranks the BSSs of a network itself (WifiCx CBSSEntry::CalculateRank: link quality + a band boost that is the same for 5 and 6 GHz + 10 for
 * SAE): two access points at -50 dBm or better all have link quality 100 and tie, so its first candidate changes from connect to connect. The driver's
 * part: the order its scan visits the channels in (Windows ends a connect scan at the first good candidate) and which of Windows' candidates it joins. */
#define OBW_PREF_NONE 0u
#define OBW_PREF_24 1u
#define OBW_PREF_5 2u
#define OBW_PREF_6 3u
#define OBW_PREF_MIN_DBM (-72) /* a candidate of the preferred band weaker than this is not preferred (link quality 56; Windows wants to roam below 50) */
struct obw_cand {
    u8 bssid[6], band; /* band 0 / 1 / 2 = 2.4 / 5 / 6 GHz */
    int rssi;
};

/* the band (0 / 1 / 2) a PreferredBand value names, 0xff for none */
OBW_INLINE u32 obw_pref_band(u32 pref) { return pref >= OBW_PREF_24 && pref <= OBW_PREF_6 ? pref - 1u : 0xffu; }

/* The access points that refused a join a moment ago. An access point can go on refusing (a status in its association response) or not answering for minutes while
 * the other ones of the network, and the other bands of the same one, are fine; one remembered BSSID is not enough then: with two such BSSs on the preferred band
 * the driver went back and forth between them and never tried another band. */
#define OBW_FAIL_N 8u
struct obw_fail {
    u8 bssid[6], used;
    u64 until; /* ms */
};
OBW_INLINE int obw_fail_is(const struct obw_fail *t, const u8 *bssid, u64 now)
{
    u32 i;

    for (i = 0; i < OBW_FAIL_N; i++)
        if (t[i].used && now < t[i].until && !memcmp(t[i].bssid, bssid, 6))
            return 1;
    return 0;
}
OBW_INLINE void obw_fail_clear(struct obw_fail *t, const u8 *bssid)
{
    u32 i;

    for (i = 0; i < OBW_FAIL_N; i++)
        if (t[i].used && !memcmp(t[i].bssid, bssid, 6))
            memset(&t[i], 0, sizeof t[i]);
}
/* a full table loses the entry that ends first */
OBW_INLINE void obw_fail_note(struct obw_fail *t, const u8 *bssid, u64 until)
{
    u32 i, at = 0;

    obw_fail_clear(t, bssid);
    for (i = 1; i < OBW_FAIL_N; i++)
        if (t[at].used && (!t[i].used || t[i].until < t[at].until))
            at = i;
    memcpy(t[at].bssid, bssid, 6);
    t[at].used = 1;
    t[at].until = until;
}

/* which of Windows' `n` connect candidates (in its order of preference) to join first: the strongest one of the preferred band that is at least OBW_PREF_MIN_DBM
 * and did not refuse a moment ago; without one (or without a preference) Windows' first that did not; its first when all did */
OBW_INLINE u32 obw_pick_cand(const struct obw_cand *c, u32 n, u32 pref, const struct obw_fail *t, u64 now)
{
    u32 i, best = 0, band = obw_pref_band(pref);
    int found = 0;

    for (i = 0; i < n && band != 0xffu; i++)
        if (c[i].band == band && c[i].rssi >= OBW_PREF_MIN_DBM && c[i].rssi < 0 && !obw_fail_is(t, c[i].bssid, now) && (!found || c[i].rssi > c[best].rssi)) {
            best = i;
            found = 1;
        }
    for (i = 0; i < n && !found; i++)
        if (!obw_fail_is(t, c[i].bssid, now)) {
            best = i;
            found = 1;
        }
    return found ? best : 0;
}

/* The candidate to try after one of the same connect task failed, or `n` when none is left. tried: bit i = candidate i was joined in this task; bands: bit b = a
 * join on band b failed in it. In this order: a usable signal, no refusal a moment ago, the preferred band (a preference is the user's word, and another access point of that band may take
 * what the first one declined), a band that did not fail yet, the stronger signal; ties stay in Windows' order. */
OBW_INLINE u32 obw_next_cand(const struct obw_cand *c, u32 n, u32 pref, u32 tried, u32 bands, const struct obw_fail *t, u64 now)
{
    u32 i, best = n, bestKey = 0, band = obw_pref_band(pref);

    for (i = 0; i < n && i < 32; i++) {
        u32 key;
        int dbm = c[i].rssi < 0 && c[i].rssi > -128 ? c[i].rssi : -127; /* 0 = not known */

        if (tried >> i & 1)
            continue;
        key = (dbm >= OBW_PREF_MIN_DBM ? 0x800u : 0) | (!obw_fail_is(t, c[i].bssid, now) ? 0x400u : 0) | (band != 0xffu && c[i].band == band ? 0x200u : 0) |
              (!(c[i].band < 3 && (bands >> c[i].band & 1)) ? 0x100u : 0) | (u32)(dbm + 128);
        if (best == n || key > bestKey) {
            best = i;
            bestKey = key;
        }
    }
    return best;
}

/* May another access point do better after a join that ended with firmware status `code` (spec appendix C: 1..99 = 802.11 reasons, 100..299 = 802.11 status codes + 100,
 * 300.. = the firmware's own)? Not after a sign of a wrong key: it is the same for every access point of the network, and each try would be one more failed login. */
OBW_INLINE int obw_join_retry(u32 code)
{
    return !(code == 2 || code == 14 || code == 15 || code == 115 || code == 316 || (code >= 358 && code <= 379) || (code >= 382 && code <= 386));
}

/* a scan's channel list {number, band}[n] with the channels of the preferred band first, the rest in their order */
OBW_INLINE void obw_scan_order(u8 (*ch)[2], u32 n, u32 pref)
{
    u32 i, j, at = 0, band = obw_pref_band(pref);

    for (i = 0; i < n && band != 0xffu; i++)
        if (ch[i][1] == band) {
            u8 c0 = ch[i][0], c1 = ch[i][1];

            for (j = i; j > at; j--) {
                ch[j][0] = ch[j - 1][0];
                ch[j][1] = ch[j - 1][1];
            }
            ch[at][0] = c0;
            ch[at][1] = c1;
            at++;
        }
}

/* The access category of a frame, as macOS chooses its data-tx ring: from the 802.1p user priority (the QoS TID when Windows wrote one), else from the three
 * precedence bits of the IP header's DSCP. Index as in the ring's client data: 0 BE, 1 BK, 2 VI, 3 VO; the ring's TID is {0, 2, 4, 6}[AC] (spec 1.8). */
OBW_INLINE u32 obw_up_ac(u32 up)
{
    static const u8 ac[8] = {0, 1, 1, 0, 2, 2, 3, 3};

    return ac[up & 7];
}
OBW_INLINE u32 obw_ac_tid(u32 ac) { return (ac & 3) * 2; }
/* the user priority an Ethernet II frame asks for: IPv4 TOS / IPv6 traffic class bits 7..5; 0 for everything else */
OBW_INLINE u32 obw_eth_up(const u8 *e, u32 len)
{
    if (len >= 16 && e[12] == 0x08 && e[13] == 0x00 && (e[14] >> 4) == 4)
        return e[15] >> 5;
    if (len >= 16 && e[12] == 0x86 && e[13] == 0xdd && (e[14] >> 4) == 6)
        return (e[14] >> 1) & 7;
    return 0;
}

/* An 802.11 data frame as Windows hands it to a Native 802.11 adapter (nwifi built it: 3 or 4 addresses, optional QoS control, LLC/SNAP) -> the Ethernet II
 * frame the firmware takes. Returns the length, 0 for a frame that is no MSDU or does not fit. *tid = the QoS TID (0 without QoS). */
OBW_INLINE u32 obw_dot11_to_eth(const u8 *f, u32 len, u8 *out, u32 cap, u32 *tid)
{
    u32 fc, hl = 24, pl;
    const u8 *da, *sa, *p;

    *tid = 0;
    if (len < 24)
        return 0;
    fc = f[0] | (u32)f[1] << 8;
    if ((fc & 0x0c) != 0x08 || (fc & 0x40)) /* a data frame with a body (subtype bit 2 clear) */
        return 0;
    if ((fc & 0x0300) == 0x0300)
        hl = 30;
    if (fc & 0x80) { /* QoS */
        if (len < hl + 2)
            return 0;
        *tid = f[hl] & 0x0f;
        hl += 2;
        if (fc & 0x8000)
            hl += 4;
    }
    if (len < hl)
        return 0;
    switch (fc & 0x0300) {
    case 0x0100: /* to the DS */
        da = f + 16;
        sa = f + 10;
        break;
    case 0x0200:
        da = f + 4;
        sa = f + 16;
        break;
    case 0x0300:
        da = f + 16;
        sa = f + 24;
        break;
    default:
        da = f + 4;
        sa = f + 10;
        break;
    }
    p = f + hl;
    pl = len - hl;
    if (pl >= 8 && p[0] == 0xaa && p[1] == 0xaa && p[2] == 0x03 && p[3] == 0 && p[4] == 0 && (p[5] == 0 || p[5] == 0xf8)) {
        if (12 + pl - 6 > cap)
            return 0;
        memcpy(out, da, 6);
        memcpy(out + 6, sa, 6);
        memcpy(out + 12, p + 6, pl - 6);
        return 12 + pl - 6;
    }
    if (14 + pl > cap || pl > 1500)
        return 0;
    memcpy(out, da, 6);
    memcpy(out + 6, sa, 6);
    out[12] = (u8)(pl >> 8);
    out[13] = (u8)pl;
    memcpy(out + 14, p, pl);
    return 14 + pl;
}

/* The reverse, for a received frame: Ethernet II -> an 802.11 data frame from the DS (addr1 = destination, addr2 = BSSID, addr3 = source), RFC 1042 LLC/SNAP
 * (bridge-tunnel for IPX and AARP as 802.1H says); `prot` sets the Protected bit (the frame was encrypted on the air; the firmware removed the cipher header). */
OBW_INLINE u32 obw_eth_to_dot11(const u8 *e, u32 len, const u8 *bssid, int prot, u8 *out, u32 cap)
{
    u32 type;

    if (len < 14)
        return 0;
    type = (u32)e[12] << 8 | e[13];
    if (24 + 8 + len - 14 > cap)
        return 0;
    out[0] = 0x08;
    out[1] = (u8)(0x02 | (prot ? 0x40 : 0));
    out[2] = out[3] = 0;
    memcpy(out + 4, e, 6);
    memcpy(out + 10, bssid, 6);
    memcpy(out + 16, e + 6, 6);
    out[22] = out[23] = 0;
    if (type < 0x600) { /* an 802.3 length: the LLC header is the payload */
        memcpy(out + 24, e + 14, len - 14);
        return 24 + len - 14;
    }
    out[24] = out[25] = 0xaa;
    out[26] = 0x03;
    out[27] = out[28] = 0;
    out[29] = (u8)(type == 0x8137 || type == 0x80f3 ? 0xf8 : 0);
    out[30] = e[12];
    out[31] = e[13];
    memcpy(out + 32, e + 14, len - 14);
    return 32 + len - 14;
}

/* element `id` of an element list: its body and length, -1 when absent */
OBW_INLINE int obw_ie(const u8 *ies, u32 len, u32 id, const u8 **body)
{
    u32 o = 0;

    while (o + 2 <= len && o + 2 + ies[o + 1] <= len) {
        if (ies[o] == id) {
            *body = ies + o + 2;
            return ies[o + 1];
        }
        o += 2 + ies[o + 1];
    }
    return -1;
}

/* what an RSN element body offers */
struct obw_rsn { u8 group[4]; u8 ccmp, psk, psk256, sae, npair, nakm; u16 caps; };
OBW_INLINE int obw_rsn_parse(const u8 *b, u32 len, struct obw_rsn *r)
{
    static const u8 oui[3] = {0x00, 0x0f, 0xac};
    u32 o, n, i;

    memset(r, 0, sizeof *r);
    if (len < 8 || obw_g16(b) != 1)
        return 0;
    memcpy(r->group, b + 2, 4);
    n = obw_g16(b + 6);
    o = 8;
    if (o + 4 * n + 2 > len)
        return 0;
    r->npair = (u8)n;
    for (i = 0; i < n; i++, o += 4)
        if (!memcmp(b + o, oui, 3) && b[o + 3] == 4)
            r->ccmp = 1;
    n = obw_g16(b + o);
    o += 2;
    if (o + 4 * n > len)
        return 0;
    r->nakm = (u8)n;
    for (i = 0; i < n; i++, o += 4)
        if (!memcmp(b + o, oui, 3)) {
            if (b[o + 3] == 2)
                r->psk = 1;
            else if (b[o + 3] == 6)
                r->psk256 = 1;
            else if (b[o + 3] == 8)
                r->sae = 1;
        }
    if (o + 2 <= len)
        r->caps = (u16)obw_g16(b + o);
    return 1;
}
/* the RSN element body for the association request the firmware sends: the access point's group cipher, CCMP, one PSK AKM (00-0F-AC:2, or :6 when the access
 * point has no :2), 16 replay counters as macOS sets, management frame protection as the access point offers / requires it. Returns 20, 0 when it cannot be built.
 * *akm = the AKM byte of AciConnect (4 = WPA2-PSK, 6 = WPA2-PSK-SHA256). */
OBW_INLINE u32 obw_rsn_build(const struct obw_rsn *r, int mfp, u8 *out, u32 *akm)
{
    static const u8 oui[3] = {0x00, 0x0f, 0xac};
    u32 caps = 0x000c;

    if (!r->ccmp || (!r->psk && !r->psk256))
        return 0;
    if ((r->caps & 0x40) || !r->psk) /* required: protection is not optional then, and SHA-256 AKMs need it */
        mfp = 1;
    if (mfp && (r->caps & 0x80))
        caps |= 0x80 | (r->caps & 0x40);
    else if ((r->caps & 0x40) || !r->psk)
        return 0;
    obw_p16(out, 1);
    memcpy(out + 2, r->group, 4);
    obw_p16(out + 6, 1);
    memcpy(out + 8, oui, 3);
    out[11] = 4;
    obw_p16(out + 12, 1);
    memcpy(out + 14, oui, 3);
    out[17] = (u8)(r->psk ? 2 : 6);
    obw_p16(out + 18, caps);
    *akm = r->psk ? 4u : 6u;
    return 20;
}

/* The same for WPA3-SAE (the firmware runs SAE from the passphrase, spec 2.7): AKM 00-0F-AC:8, protection of management frames on (required when the access
 * point requires it). *akm = 8. */
OBW_INLINE u32 obw_rsn_build_sae(const struct obw_rsn *r, u8 *out, u32 *akm)
{
    static const u8 oui[3] = {0x00, 0x0f, 0xac};

    if (!r->ccmp || !r->sae || !(r->caps & 0x80))
        return 0;
    obw_p16(out, 1);
    memcpy(out + 2, r->group, 4);
    obw_p16(out + 6, 1);
    memcpy(out + 8, oui, 3);
    out[11] = 4;
    obw_p16(out + 12, 1);
    memcpy(out + 14, oui, 3);
    out[17] = 8;
    obw_p16(out + 18, 0x008cu | (r->caps & 0x40u));
    *akm = 8;
    return 20;
}

/* Is the element one that Windows' own WPA2-Personal path takes as it is: CCMP pairwise, exactly the AKM PSK, a CCMP or TKIP group, protection not required? */
OBW_INLINE int obw_rsn_plain_psk(const struct obw_rsn *r)
{
    return r->ccmp && r->psk && r->nakm == 1 && !(r->caps & 0x40) && r->group[0] == 0x00 && r->group[1] == 0x0f && r->group[2] == 0xac &&
           (r->group[3] == 4 || r->group[3] == 2);
}

/* Security design (b), spec 6.4.6: a network this driver joins through the firmware's own supplicant (PSK-SHA256, SAE, a transition mix, required protection)
 * is shown to Windows as WPA2-Personal, the one handshake the driver can play toward Windows. A copy of the beacon / probe response `fr` goes to `out` with the
 * RSN element replaced by the canonical WPA2-PSK / CCMP one and the RSNX element left out. Returns the new length, 0 when it does not fit. */
OBW_INLINE u32 obw_frame_as_wpa2(const u8 *fr, u32 fl, u8 *out, u32 cap)
{
    static const u8 canon[22] = {0x30, 20, 1, 0, 0x00, 0x0f, 0xac, 4, 1, 0, 0x00, 0x0f, 0xac, 4, 1, 0, 0x00, 0x0f, 0xac, 2, 0, 0};
    u32 o = 36, n = 36;

    if (fl < 36 || fl + 22 > cap)
        return 0;
    memcpy(out, fr, 36);
    while (o + 2 <= fl && o + 2 + fr[o + 1] <= fl) {
        u32 el = 2u + fr[o + 1];

        if (fr[o] == 0x30) {
            memcpy(out + n, canon, 22);
            n += 22;
        } else if (fr[o] != 244) {
            memcpy(out + n, fr + o, el);
            n += el;
        }
        o += el;
    }
    return n;
}

/* The operating channel of a BSS from the elements of its beacon / probe response: width in MHz and the center channel number. `primary` = the channel the
 * frame was heard on, band 0 / 1 / 2. 2.4 and 5 GHz: HT Operation (61: secondary channel offset), VHT Operation (192: width, the two center segments).
 * 6 GHz: the 6 GHz Operation Information of HE Operation (ext 36). Any band: the EHT Operation Information (ext 106), which alone names 320 MHz. `max` = the
 * widest channel wanted: a wider BSS is given as the part of it the narrower elements name (a 320 MHz BSS announces its primary 160 MHz in HE Operation). An
 * element that does not fit its own length is ignored; a center that cannot hold the primary gives 20 MHz. */
OBW_INLINE void obw_bss_width(const u8 *ies, u32 len, u32 primary, u32 band, u32 max, u32 *width, u32 *center)
{
    u32 o = 0, w = 20, c = primary, d;

    while (o + 2 <= len && o + 2 + ies[o + 1] <= len) {
        const u8 *v = ies + o + 2;
        u32 id = ies[o], l = ies[o + 1];

        if (id == 61 && l >= 2 && band != 2 && w < 40) {
            if ((v[1] & 3) == 1) {
                w = 40;
                c = primary + 2;
            } else if ((v[1] & 3) == 3) {
                w = 40;
                c = primary - 2;
            }
        } else if (id == 192 && l >= 3 && band == 1 && v[0] >= 1 && w < 160) {
            if (v[2] && (v[2] > v[1] ? v[2] - v[1] : v[1] - v[2]) == 8) {
                w = 160;
                c = v[2];
            } else if (w < 80) {
                w = 80;
                c = v[1];
            }
        } else if (id == 255 && l >= 7 && v[0] == 36 && band == 2 && w < 160) {
            u32 par = v[1] | (u32)v[2] << 8 | (u32)v[3] << 16, q = 7; /* past the parameters, the BSS color and the basic MCS set */

            if (par & 0x4000)
                q += 3; /* VHT Operation Information */
            if (par & 0x8000)
                q += 1; /* Max Co-Hosted BSSID Indicator */
            if ((par & 0x20000) && q + 5 <= l) { /* 6 GHz Operation Information: primary, control, the two center segments, minimum rate */
                u32 cw = v[q + 1] & 3;

                if (cw == 3 && v[q + 3]) {
                    w = 160;
                    c = v[q + 3];
                } else if (cw >= 1) {
                    w = cw == 1 ? 40 : 80;
                    c = v[q + 2];
                }
            }
        } else if (id == 255 && l >= 9 && v[0] == 106 && (v[1] & 1)) { /* parameters, 4 bytes of basic MCS, then control and the two center segments */
            u32 cw = v[6] & 7;

            if (cw == 4 && v[8] && max >= 320) {
                w = 320;
                c = v[8];
            } else if (cw == 3 && v[8] && w < 160 && max >= 160) {
                w = 160;
                c = v[8];
            } else if ((cw == 1 || cw == 2) && w < (cw == 1 ? 40u : 80u)) {
                w = cw == 1 ? 40 : 80;
                c = v[7];
            }
        }
        o += 2 + l;
    }
    d = c > primary ? c - primary : primary - c;
    if (w > 20 && (d >= w / 10 || (d & 3) != 2)) { /* a 20 MHz step is 4 channel numbers: the primary lies 2, 6, 10, .. from the center and inside the width */
        w = 20;
        c = primary;
    }
    *width = w;
    *center = c;
}
/* the highest PHY rate of two spatial streams at a width, kbit/s: EHT (MCS 13), HE (MCS 11), else VHT / HT (short guard interval) */
OBW_INLINE u32 obw_top_rate(u32 width, int eht, int he)
{
    u32 i = width >= 320 ? 4u : width >= 160 ? 3u : width >= 80 ? 2u : width >= 40 ? 1u : 0u;
    static const u32 e[5] = {344100, 688200, 1441200, 2882400, 5764700}, h[5] = {286800, 573500, 1201000, 2402000, 2402000},
                     v[5] = {173300, 400000, 866700, 1733300, 1733300};

    return eht ? e[i] : he ? h[i] : v[i];
}

#endif
