#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Sasha Kot
# Rules for the tracked files: no binaries, keys, private paths or addresses, no captured firmware data, SPDX tags in sources.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 2
bad=0
deny() { # <what> <grep flags> <pattern>
    local rc=0
    git grep "$2" -e "$3" -- . ':(exclude)tools/check-tree.sh' || rc=$?
    [ $rc -eq 1 ] || { echo "check-tree: $1"; bad=1; }
}
oct='(25[0-5]|2[0-4][0-9]|1[0-9][0-9]|[1-9]?[0-9])'
deny 'private path or address' -InHE '/home/[a-z][a-z0-9_-]*/|/Users/[A-Za-z][A-Za-z0-9_.-]*/|(^|[^0-9.])(192\.168|10\.'"$oct"')\.'"$oct"'\.'"$oct"'([^0-9.]|$)'
deny 'key or token' -InHE '-----BEGIN [A-Z ]*(PRIVATE KEY|CERTIFICATE)-----|\bgh[pousr]_[A-Za-z0-9]{30,}'
files() { git ls-files -- . ':(exclude)deps'; }
if files | grep -iE '\.(sys|dll|exe|efi|cat|cer|pdb|lib|obj|pfx|pem|key|bin|dmg|ipsw|im4p|macho)$'; then echo "check-tree: binary or key file"; bad=1; fi
# recordings of Apple firmware and kernels stay out of every repository
if files | grep -E '(^|/)(agx_(replay|ktab|k6|pwrblk|dvfs)[^/]*|kernel_vectors|g10_vary)\.h$|_(cap|ub|att)\.h$'; then echo "check-tree: captured data"; bad=1; fi
while read -r size name; do
    [ "$size" -le 400000 ] || { echo "check-tree: $name has $size bytes; large data does not belong here"; bad=1; }
done < <(files | tr '\n' '\0' | xargs -0 stat -c '%s %n')
while read -r f; do
    head -n 10 "$f" | grep -q 'SPDX-License-Identifier:' || { echo "check-tree: no SPDX tag: $f"; bad=1; }
done < <(files | grep -E '\.(c|cpp|h|py|sh|ps1|inf)$')
[ $bad = 0 ] && echo "check-tree: ok"
exit $bad
