#!/bin/bash
set -eu

cd "$(dirname "$0")"
CXX=${CXX:-g++}
mode=debug

usage() { echo "Usage: $0 [debug|release] [-- GoogleTest arguments]"; }
while [[ $# -gt 0 ]]; do
    case "$1" in
        debug|release) mode=$1 ;;
        --) shift; break ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
    shift
done

flags=(-O0 -g)
if [[ $mode == release ]]; then flags=(-O2 -g -DNDEBUG); fi
output="build/$mode"
mkdir -p "$output"

echo "[$mode] Compiling tests with $CXX ${flags[*]}"
"$CXX" -std=c++26 "${flags[@]}" -Wall -Wextra -Wpedantic -I. \
    tests/sqlpp_tests.cpp tests/header_test.cpp \
    -lsqlite3 -lgtest_main -lgtest -pthread \
    -o "$output/sqlpp_tests"

echo "[$mode] Running runtime tests"
"./$output/sqlpp_tests" "$@"

echo "[$mode] Checking compiler diagnostics (these examples must fail compilation)"
for source in diagnostics/compile_fail/*.cpp; do
    log="$output/$(basename "$source" .cpp).log"
    expected=$(sed -n 's|^// expected-error: ||p' "$source")
    if "$CXX" -std=c++26 "${flags[@]}" -fsyntax-only -I. "$source" > "$log" 2>&1; then
        printf '[%s] FAIL: %s compiled successfully; expected an error\n' "$mode" "$source" >&2
        exit 1
    fi
    # Check the intended message and a reference to the consumer's source.
    if [ -z "$expected" ] || ! grep -F "$expected" "$log" > /dev/null || \
        ! grep -E "^$source:[0-9]+:" "$log" > /dev/null; then
        printf '[%s] FAIL: %s is missing the expected diagnostic or source location\n' "$mode" "$source" >&2
        cat "$log" >&2
        exit 1
    fi
    echo "[$mode] PASS: $(basename "$source" .cpp)"
done
echo "[$mode] All tests passed"
