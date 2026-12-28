#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Sasha Kot
# Run tools/build.ps1 on a Windows build machine over ssh and fetch the result.
#   tools/remote-build.sh <ssh host> [arguments of build.ps1]
# Copies the tracked files of this tree and of deps/openboot (what the drivers need of it) to OB_REMOTE_DIR
# (default C:/build/openboot-windows-drivers), builds there and unpacks the result to out/.
# When the machine has C:\tools\ewdk-env.cmd (a wrapper around SetupBuildEnv.cmd of a mounted EWDK), that kit is used;
# otherwise the packages of tools/kit.json. The build is unsigned; no key is read or copied.
set -euo pipefail
host=${1:?usage: remote-build.sh <ssh host> [arguments of build.ps1]}
shift
top=$(cd "$(dirname "$0")/.." && pwd)
dir=${OB_REMOTE_DIR:-C:/build/openboot-windows-drivers}
win=${dir//\//\\}
for a in "$@"; do [[ $a =~ ^[A-Za-z0-9_./:%\\*-]+$ ]] || { echo "remote-build: unsupported argument '$a'" >&2; exit 2; }; done
dirty() { [ -z "$(git -C "$1" status --porcelain --untracked-files=no --ignore-submodules=none)" ] || echo "-dirty"; }
source=$(git -C "$top" rev-parse HEAD)$(dirty "$top")
openboot=$(git -C "$top/deps/openboot" rev-parse HEAD)$(dirty "$top/deps/openboot")

ssh "$host" "(if exist $win\\src rmdir /s /q $win\\src) & (if exist $win\\out rmdir /s /q $win\\out) & mkdir $win\\src"
{
    git -C "$top" ls-files drivers common packages tools
    git -C "$top/deps/openboot" ls-files shared include openboot/src | grep -E '\.[ch]$' | sed 's#^#deps/openboot/#'
} | tar -C "$top" -cf - -T - | ssh "$host" "tar -xf - -C $win\\src"
kit=nuget
env=
if ssh "$host" 'if exist C:\tools\ewdk-env.cmd echo yes' | grep -q yes; then
    kit=ewdk
    env='call C:\tools\ewdk-env.cmd x86_arm64 >nul 2>&1 & '
fi
ssh "$host" "${env}set OB_SOURCE_COMMIT=$source& set OB_OPENBOOT_COMMIT=$openboot& powershell -NoProfile -ExecutionPolicy Bypass -File $win\\src\\tools\\build.ps1 -Kit $kit -Out $win\\out $*"
rm -rf "$top/out"
mkdir -p "$top/out"
ssh "$host" "tar -cf - -C $win\\out ." | tar -C "$top/out" -xf -
(cd "$top/out" && sha256sum -c --quiet SHA256SUMS && echo "remote-build: $(grep -c /package/ SHA256SUMS) package files in out/")
