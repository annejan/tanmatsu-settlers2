#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# `reuse lint` for this repository, with one exception. `reuse lint` skips
# the submodules and does not know what the build gets from ESP-IDF, so a
# licence of only those parts can count as unused:
#   bzip2-1.0.6                          bzip2
#   Unlicense                            stb_vorbis, port-kit
#   BSD-2-Clause                         port-kit, ESP-IDF
#   Apache-2.0, BSD-3-Clause, ISC        ESP-IDF and the components
#   GCC-exception-3.1, GPL-3.0-or-later  libstdc++, libgcc; the binary
# Their texts must stay in LICENSES/, because they go into metadata/LICENSE
# with the app. Everything else must be compliant.
#   tools/reuse-check.sh

set -euo pipefail
cd "$(dirname "$0")/.."

# Also checked here: metadata/LICENSE is what tools/mklicense.sh makes.
elsewhere="bzip2-1.0.6 Unlicense BSD-2-Clause Apache-2.0 BSD-3-Clause ISC GCC-exception-3.1 GPL-3.0-or-later"
for l in $elsewhere; do
    test -f "LICENSES/$l.txt" || { echo "LICENSES/$l.txt is missing"; exit 1; }
done
tools/mklicense.sh - | cmp - metadata/LICENSE || { echo "Run tools/mklicense.sh"; exit 1; }

# reuse lint exits 1 on any finding: the check below decides.
report=$(reuse lint --json || true)
printf '%s' "$report" | python3 -c '
import json, sys
elsewhere = set(sys.argv[1].split())
report = json.load(sys.stdin)
problems = {k: v for k, v in report["non_compliant"].items() if v}
unused = set(problems.pop("unused_licenses", []))
if unused - elsewhere:
    problems["unused_licenses"] = sorted(unused - elsewhere)
if problems:
    print(json.dumps(problems, indent=2))
    sys.exit(1)
print("REUSE: compliant (some licences are of parts outside this repository only)")
' "$elsewhere"
