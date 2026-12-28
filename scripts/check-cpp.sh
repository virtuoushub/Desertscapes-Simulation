#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
cd -- "$root"
if (($# > 1)); then
    echo "Usage: bash scripts/check-cpp.sh [base-ref]" >&2
    exit 2
fi
for tool in bear clang-format git-clang-format clang-tidy cppcheck make python3; do
    command -v "$tool" >/dev/null || {
        printf 'Missing %s; see README.md#c-quality-checks for setup.\n' "$tool" >&2
        exit 2
    }
done
base=$(git rev-parse --verify --end-of-options "${1:-HEAD}^{commit}")
out=$(mktemp -d "${TMPDIR:-/tmp}/desert-cpp-quality.XXXXXX")
out=$(cd -- "$out" && pwd -P)
printf 'C++ quality evidence: %s\n' "$out"

status=0
git-clang-format --binary clang-format --style file --diff "$base" -- \
    Code tests scripts/obj-verification ':(exclude)Code/Include/stb_image_write.h' \
    2>&1 | tee "$out/format.log" || status=1

# Fresh output paths force compilation without disturbing the regular build.
bear --output "$out/compile_commands.json" -- make -C G++ \
    "OBJDIR=$out/obj" "TARGETDIR=$out/bin" 2>&1 | tee "$out/build.log"

# Let cppcheck model the standard library instead of parsing the explicit glibc include path.
# Keep Bear's original database for clang-tidy and for editor use.
python3 - "$out" <<'PY'
import json
import sys
from pathlib import Path

out = Path(sys.argv[1])
entries = json.loads((out / 'compile_commands.json').read_text())
if not entries:
    sys.exit('Bear captured no compile commands')
(out / 'sources.txt').write_text(''.join(f"{entry['file']}\n" for entry in entries))
for entry in entries:
    entry['arguments'] = [arg for arg in entry['arguments'] if arg != '-I/usr/include']
(out / 'cppcheck-compile-commands.json').write_text(json.dumps(entries, indent=2) + '\n')
PY

# Report existing analyzer findings without turning them into a formatting gate.
mapfile -t sources <"$out/sources.txt"
clang-tidy -p "$out" "${sources[@]}" 2>&1 | tee "$out/clang-tidy.log" || status=1
cppcheck --project="$out/cppcheck-compile-commands.json" \
    --enable=warning,performance,portability --suppress='*:*/stb_image_write.h' \
    2>&1 | tee "$out/cppcheck.log" || status=1
exit "$status"
