#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Sasha Kot
# Every host test, in parallel. Usage: tests/run.sh [suite...]   suites: obans obhid obbt obusbc obwlan tb
# Not run: agxkmd and agxumd need headers that are not published (drivers/gpu/agxkmd/README.md), agxpkg and winetests need more.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 2
[ -d deps/openboot/shared ] || { echo "run.sh: no OpenBoot sources: git submodule update --init" >&2; exit 2; }
suites=("$@")
[ ${#suites[@]} -gt 0 ] || suites=(obans obhid obbt obusbc obwlan tb)
logs=$(mktemp -d)
trap 'rm -rf "$logs"' EXIT
declare -A pid
for s in "${suites[@]}"; do
    [ -d "tests/${s}_host" ] || { echo "run.sh: unknown suite $s" >&2; exit 2; }
    if [ -f "tests/${s}_host/Makefile" ]; then make -C "tests/${s}_host" test; else bash "tests/${s}_host/run.sh"; fi > "$logs/$s" 2>&1 &
    pid[$s]=$!
done
fail=0
for s in "${suites[@]}"; do
    if wait "${pid[$s]}"; then echo "PASS $s"; else echo "FAIL $s"; tail -n 40 "$logs/$s"; fail=1; fi
done
exit $fail
