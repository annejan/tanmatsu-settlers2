#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Makes the folder that S2_ROOT names for runs on the PC: links to the game
# data, and a real folder user/ for settings, logs and savegames.
#   tools/make-test-root.sh <folder> <installed game with DATA and GFX> [<folder RTTR>]
#   S2_ROOT=<folder> build/host/settlers2
# RTTR is upstream's data/RTTR; the translations (*.mo) are only in the RTTR
# folder of a built or installed Return to the Roots.

set -euo pipefail

if [ $# -lt 2 ]; then
    sed -n 's/^#   tools/usage: tools/p' "$0" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")/.." && pwd)
root=$1
game=$(realpath "$2")
rttr=$(realpath "${3:-$here/components/s25rttr/s25client/data/RTTR}")

for need in "$game/DATA/RESOURCE.DAT" "$game/GFX/PALETTE/PAL5.BBM" "$rttr/gamedata" "$rttr/sound.scs"; do
    [ -e "$need" ] || { echo "$need is missing" >&2; exit 1; }
done
mkdir -p "$root/user"
ln -sfn "$game" "$root/S2"
ln -sfn "$rttr" "$root/RTTR"
echo "S2_ROOT=$(realpath "$root")"
