#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Writes metadata/LICENSE, the licence file that goes into the app
# repository package with the binary: the overview (LICENSE), then the full
# text of every licence in LICENSES/. The GPL asks that its text travels with
# the program, and most of the others ask for the same.
#   tools/mklicense.sh        writes metadata/LICENSE
#   tools/mklicense.sh -      prints it

set -euo pipefail
export LC_ALL=C  # the same order of the texts everywhere
cd "$(dirname "$0")/.."

text() {
    cat LICENSE
    for f in LICENSES/*.txt; do
        id=$(basename "$f" .txt)
        printf '\n\n==============================================================================\n%s\n==============================================================================\n\n' "$id"
        cat "$f"
    done
}

if [ "${1:-}" = - ]; then
    text
else
    text > metadata/LICENSE
    echo "metadata/LICENSE: $(wc -c < metadata/LICENSE) bytes"
fi
