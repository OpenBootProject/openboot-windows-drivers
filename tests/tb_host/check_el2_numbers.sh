#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Sasha Kot
# Every OBTB_EL2_* DPX and DP_CLK number of obtb_el2.h equals the define of the pinned OpenBoot (compile-time asserts), and a planted wrong
# number is caught. Usage: check_el2_numbers.sh
set -u
root=$(cd "$(dirname "$0")/../.." && pwd)
src=$root/deps/openboot/openboot/src
cc=${CC:-cc}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail=0
bad() { echo "check_el2_numbers: FAIL: $*" >&2; fail=1; }

cat >"$tmp/numcheck.c" <<'EOC'
#ifndef EL2_HVC_FID_DCP_FLIP
#error "the DCP_FLIP FID was not passed"
#endif
#include "dcpx/dcpx_svc_core.h"
#include "tbsvc/tbsvc.h"
#include "tbsvc/tbsvc_dpclk.h"
#include "obtb_el2.h"
#define EQ(a, b) _Static_assert((long long)(a) == (long long)(b), #a " != " #b)
EQ(OBTB_EL2_FID_DCP_FLIP, EL2_HVC_FID_DCP_FLIP);
EQ(OBTB_EL2_FID_DPCLK, TBSVC_FID(TBSVC_CALL_DPCLK));
EQ(OBTB_EL2_DPX_OP_PROBE, DCPF_OP_PROBE);
EQ(OBTB_EL2_DPX_OP_TUNNEL, DCPX_OP_DPX_TUNNEL);
EQ(OBTB_EL2_DPX_OP_CALL_GET, DCPX_OP_DPX_CALL_GET);
EQ(OBTB_EL2_DPX_OP_REPLY, DCPX_OP_DPX_REPLY);
EQ(OBTB_EL2_DPX_OP_EV_ACK, DCPX_OP_DPX_EV_ACK);
EQ(OBTB_EL2_DPX_TUN_FLAG_FWD, DCPX_TUN_FLAG_FWD);
EQ(OBTB_EL2_DPX_LF_TRAIN, DCPX_LF_TRAIN);
EQ(OBTB_EL2_DPX_CAP_DISPLAYS, DCPF_CAP_DISPLAYS);
EQ(OBTB_EL2_DPX_PROBE_BOUND, DCPX_PROBE_BOUND);
EQ(OBTB_EL2_DPX_PROBE_STAGE_SHIFT, DCPX_PROBE_STAGE_SHIFT);
EQ(OBTB_EL2_DPX_TUN_PORT_SHIFT, DCPX_TUN_PORT_SHIFT);
EQ(OBTB_EL2_DPX_TUN_K_SHIFT, DCPX_TUN_K_SHIFT);
EQ(OBTB_EL2_DPX_TUN_DIR_SHIFT, DCPX_TUN_DIR_SHIFT);
EQ(OBTB_EL2_DPX_TUN_FLAGS_SHIFT, DCPX_TUN_FLAGS_SHIFT);
EQ(OBTB_EL2_DPX_NDISPLAYS, DCPX_NSESS);
EQ(OBTB_EL2_DPX_OK, DCPF_OK);
EQ(OBTB_EL2_DPX_E_NOSYS, DCPF_E_NOT_SUPPORTED);
EQ(OBTB_EL2_DPX_E_INVALID, DCPF_E_INVALID);
EQ(OBTB_EL2_DPX_E_BUSY, DCPF_E_BUSY);
EQ(OBTB_EL2_DPX_E_NO_SESSION, DCPF_E_NO_SESSION);
EQ(OBTB_EL2_DPX_E_NO_PIPE, DCPF_E_NO_PIPE);
EQ(OBTB_EL2_DPX_ST_ATTACHED, DCPX_ST_ATTACHED);
EQ(OBTB_EL2_DPX_ST_LINKED, DCPX_ST_LINKED);
EQ(OBTB_EL2_DPX_ST_MODESET, DCPX_ST_MODESET);
EQ(OBTB_EL2_DPX_ST_DEAD, DCPX_ST_DEAD);
EQ(OBTB_EL2_DPX_LK_IDLE, DCPX_LK_IDLE);
EQ(OBTB_EL2_DPX_LK_VALIDATE, DCPX_LK_VALIDATE);
EQ(OBTB_EL2_DPX_LK_CONNECT, DCPX_LK_CONNECT);
EQ(OBTB_EL2_DPX_LK_REQUEST, DCPX_LK_REQUEST);
EQ(OBTB_EL2_DPX_LK_LINKING, DCPX_LK_LINKING);
EQ(OBTB_EL2_DPX_LK_LINKED, DCPX_LK_LINKED);
EQ(OBTB_EL2_DPX_LK_RELEASING, DCPX_LK_RELEASING);
EQ(OBTB_EL2_DPX_LK_FAILED, DCPX_LK_FAILED);
EQ(OBTB_EL2_DPCLK_QUERY, TBSVC_DPCLK_QUERY);
EQ(OBTB_EL2_DPCLK_SET, TBSVC_DPCLK_SET);
EQ(OBTB_EL2_DPCLK_STATUS, TBSVC_DPCLK_STATUS);
int main(void) { return 0; }
EOC

# el2_guest_cfg.h needs the build's dbg_cfg.h, so its FID is read from the line and passed as a define
fid=$(sed -n 's/^#define EL2_HVC_FID_DCP_FLIP[ \t]*\(0x[0-9A-Fa-f]*U\).*/\1/p' "$src/el2_guest_cfg.h")
[ -n "$fid" ] || bad "EL2_HVC_FID_DCP_FLIP not found in el2_guest_cfg.h"
check() { "$cc" -DEL2_HVC_FID_DCP_FLIP="${fid:-0}" -std=gnu11 -fsyntax-only -I"$src" -I"$src/dcpx" -I"$src/tbsvc" -I"$root/deps/openboot/tests/dbg_host" -I"$root/common/thunderbolt" "$1" 2>&1; }
o=$(check "$tmp/numcheck.c") || { echo "$o" | head -8 >&2; bad "a number differs from the EL2 define"; }
sed 's/^EQ(OBTB_EL2_FID_DCP_FLIP, EL2_HVC_FID_DCP_FLIP);/EQ(OBTB_EL2_FID_DCP_FLIP, EL2_HVC_FID_DCP_FLIP + 1);/' "$tmp/numcheck.c" >"$tmp/plant.c"
cmp -s "$tmp/plant.c" "$tmp/numcheck.c" && bad "self-test: the wrong number was not planted"
check "$tmp/plant.c" >/dev/null && bad "self-test: a planted wrong number was not caught"
[ $fail = 0 ] && echo "check_el2_numbers: PASS"
exit $fail
