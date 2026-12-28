#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Sasha Kot
# The debug page stays registered across D0 transitions: obhid_dbg_stop is called from ReleaseHardware and not from D0Exit.
set -u
drv=$(cd "$(dirname "$0")/../.." && pwd)/drivers/input/apple-keyboard-trackpad/kmdf/obhid_drv.c
calls() { awk -v fn="$1" 'index($0, fn "(") && /^[A-Za-z]/ && !/;[[:space:]]*$/ {f=1} f && /obhid_dbg_stop\(/ {n++} f && /^}/ {f=0} END {print n + 0}' "$drv"; }
grep -q '^NTSTATUS ObhidEvtD0Exit(' "$drv" || { echo "check_page_lifetime: ObhidEvtD0Exit not found" >&2; exit 1; }
[ "$(calls ObhidEvtD0Exit)" = 0 ] || { echo "check_page_lifetime: ObhidEvtD0Exit calls obhid_dbg_stop" >&2; exit 1; }
[ "$(calls ObhidEvtReleaseHardware)" -ge 1 ] || { echo "check_page_lifetime: ObhidEvtReleaseHardware does not call obhid_dbg_stop" >&2; exit 1; }
echo "check_page_lifetime: ok"
