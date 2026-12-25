#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Builds and runs the PC tests of port/badge and port/audio, with the address
# and undefined-behaviour sanitizers and then with the thread sanitizer.
#   run.sh OUTPUT_FOLDER [MUSIC.ogg]
# Needs managed_components/ (a badge build fetches it). MUSIC is 44100 Hz.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
part=$(cd "$here/../../.." && pwd)
repo=$(cd "$part/../.." && pwd)
engine=$part/s25client
out=$1
music=$(realpath "${2:-/dev/null}")
mkdir -p "$out"
cd "$out"

includes=(-I"$here/fake" -I"$part/port" -I"$part/port/badge" -I"$part/port/audio" -I"$part/port/render" -I"$part/port/terrain"
    -I"$repo"/managed_components/badgeteam__badge-bsp -I"$repo"/port-kit/components/tpk_{display,crashlog,audio,sdlog}/include
    -I"$engine"/libs/{driver,common}/include -I"$engine"/external/libutil/libs/common/include -I"$part/stb"
    -I"$engine"/external/libendian/include)
includes+=(-isystem "$repo/components/boost/boost_1_86_0")
for kind in address,undefined thread; do
    flags=(-g -O1 -DRTTR_ENABLE_ASSERTS=0 -Wall -Wextra "-fsanitize=$kind" -fno-sanitize-recover=undefined)
    gcc -std=gnu17 "${flags[@]}" "${includes[@]}" -c "$here/../s2_screen.c" -o screen.o
    gcc -std=gnu17 -g -O1 -w "-fsanitize=$kind" -c "$part/stb/stb_vorbis.c" -o vorbis.o
    gcc -std=gnu17 -g -O1 -w "-fsanitize=$kind" "${includes[@]}" -c "$part/port/render/rd2d.c" -o rd2d.o
    g++ -std=gnu++17 "${flags[@]}" "${includes[@]}" "$here/test_badge.cpp" "$here"/../s2_{keys,script,video}.cpp \
        "$engine"/libs/driver/src/VideoDriver.cpp screen.o rd2d.o -o test_badge -pthread
    g++ -std=gnu++17 "${flags[@]}" "${includes[@]}" "$here/test_audio.cpp" "$part/port/audio/AudioTanmatsu.cpp" \
        "$engine"/libs/driver/src/AudioDriver.cpp vorbis.o -o test_audio -pthread
    g++ -std=gnu++17 "${flags[@]}" "${includes[@]}" "$here/test_autotest.cpp" "$here"/../s2_{keys,script}.cpp \
        -o test_autotest -pthread
    echo "== $kind"
    ./test_badge
    ./test_autotest
    ./test_audio "$music"
done
