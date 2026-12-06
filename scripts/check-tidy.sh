#!/bin/bash
#
# Check the C++ sources under code/ with clang-tidy.
#
#   bash scripts/check-tidy.sh          # report, exit 1 on any finding
#   bash scripts/check-tidy.sh --fix    # apply the fixes clang-tidy suggests
#
# The checks live in .clang-tidy. A compilation database is required for
# clang-tidy to see the right include paths, so the script configures a throwaway
# CMake build in a temporary directory with CMAKE_CXX_SCAN_FOR_MODULES=OFF:
# CMake 3.28+ otherwise passes .modmap arguments that clang-tidy cannot parse.
# Only translation units listed in the database are checked; files that are not
# part of any target are skipped rather than guessed at.
#
# Requires clang-tidy, clang++ and cmake: apt install clang-tidy clang cmake.

set -uo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 1

FIX=0
case "${1:-}" in
    --fix) FIX=1 ;;
    -h | --help)
        sed -n '2,16p' "${BASH_SOURCE[0]}" | sed -e 's/^# \{0,1\}//'
        exit 0
        ;;
    "") ;;
    *)
        echo "usage: $0 [--fix]" >&2
        exit 2
        ;;
esac

for tool in clang-tidy clang++ cmake python3; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "$tool not installed: apt install clang-tidy clang cmake python3" >&2
        exit 1
    fi
done

TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT

if ! cmake -S code -B "$TMPDIR/build" \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON >"$TMPDIR/cmake.log" 2>&1; then
    cat "$TMPDIR/cmake.log" >&2
    exit 1
fi

mapfile -t files < <(python3 -c 'import json,sys;print("\n".join(sorted(set(e["file"] for e in json.load(open(sys.argv[1]))))))' "$TMPDIR/build/compile_commands.json")
if [ "${#files[@]}" -eq 0 ]; then
    echo "no translation units in compilation database" >&2
    exit 1
fi

printf '%s, %s translation units\n' "$(clang-tidy --version | head -1)" "${#files[@]}"

ARGS=(-quiet -p "$TMPDIR/build")
PARALLEL=4
if [ "$FIX" -eq 1 ]; then
    ARGS+=(-fix)
    # Fixes rewrite source files; run serially so shared headers are not
    # written by several clang-tidy processes at once.
    PARALLEL=1
fi

# Each clang-tidy writes its own diagnostics and xargs keeps going after a
# finding, so the whole set is reported in one run.
FAILED=0
printf '%s\n' "${files[@]}" | xargs -P "$PARALLEL" -I{} clang-tidy "${ARGS[@]}" {} >"$TMPDIR/tidy.log" 2>&1 || FAILED=1
cat "$TMPDIR/tidy.log"

# clang-tidy exits 0 on warnings unless WarningsAsErrors is set; detect findings
# from the diagnostics themselves so the script matches check-format.sh's exit
# contract. Lines like '31092 warnings generated.' do not carry ': warning:'.
if grep -qE ': (warning|error):' "$TMPDIR/tidy.log"; then
    FAILED=1
fi

if [ "$FAILED" -ne 0 ]; then
    if [ "$FIX" -eq 1 ]; then
        echo "some findings could not be fixed automatically" >&2
    else
        echo "run '$0 --fix' to apply fixes, or add NOLINT where intentional" >&2
    fi
else
    echo "no clang-tidy findings"
fi
exit "$FAILED"
