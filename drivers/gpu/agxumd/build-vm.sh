#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Sasha Kot
# Unsigned ARM64 build of agxumd.dll on the Windows build VM, in its own directory C:\build\agxumd-night (nothing else on the VM is touched).
# Usage: drivers/gpu/agxumd/build-vm.sh   -> fetches obj\ results and logs to ./scratch/agxkmd-night-build/umd-<timestamp>/
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
host=${AGXUMD_VM:-build-vm}
ts=$(date +%Y%m%d-%H%M%S)
out=./scratch/agxkmd-night-build/umd-$ts
mkdir -p "$out"
# the core files the DLL links (agx_render_replay.c unchanged and its header closure) come from the HEAD of deps/openboot by default, so that a contributor's half-edited
# working tree cannot break the build; AGXUMD_CORE_FROM=worktree takes the working tree.  Staged under the output directory.
core=$(cd "$here/../../../deps/openboot/shared/agx" && pwd)
mkdir -p "$out/agx-src"
core_files="agx.h agx_chan.h agx_fwinit.h agx_fwring.h agx_mm.h agx_os.h agx_pwrblk.h agx_pwrblk2.h agx_render.h agx_render_replay.c agx_render_replay.h agx_uat.h agx_submit_abi.c agx_submit_abi.h agx_user_block.h agx_user_seen.h"
for f in $core_files; do
    if [ "${AGXUMD_CORE_FROM:-head}" = worktree ]; then cp "$core/$f" "$out/agx-src/$f"; else git -C "$core" show "HEAD:shared/agx/$f" > "$out/agx-src/$f"; fi
done
ssh "$host" '(if exist C:\build\agxumd-night rmdir /s /q C:\build\agxumd-night) & mkdir C:\build\agxumd-night & mkdir C:\build\agxumd-night\agx & mkdir C:\build\agxumd-night\gen'
scp -q "$here"/build-night.cmd "$here"/*.c "$here"/*.h "$host:C:/build/agxumd-night/"
scp -q "$out"/agx-src/* "$host:C:/build/agxumd-night/agx/"
scp -q "$here"/gen/*.h "$host:C:/build/agxumd-night/gen/"
rc=0
ssh "$host" 'C:\build\agxumd-night\build-night.cmd' > "$out/build.log" 2>&1 || rc=$?
for f in agxumd.dll agxumd.pdb agxumd.map; do scp -q "$host:C:/build/agxumd-night/obj/$f" "$out/" || true; done
(cd "$out" && sha256sum agxumd.dll agxumd.pdb agxumd.map 2>/dev/null > SHA256SUMS || true)
echo "results in $out (build.log, rc=$rc)"
grep -E 'agxumd-night:|error|warning|rc=|OpenAdapter12|machine|DLL' "$out/build.log" | head -50 || true
exit $rc
